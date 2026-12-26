//! Single-flight, bounded sensor transport. Never wait for hardware on the UI or sampler thread.
use std::io::{self, Read, Write};
use std::os::windows::ffi::OsStringExt;
use std::os::windows::io::{AsRawHandle, FromRawHandle, OwnedHandle};
use std::os::windows::process::CommandExt;
use std::process::{Child, Command, Stdio};
use std::ptr::{null, null_mut};
use std::sync::Mutex;
use std::time::{Duration, Instant};
use windows_sys::Win32::System::{
    JobObjects::*,
    Pipes::PeekNamedPipe,
    Threading::{WaitForSingleObject, CREATE_NO_WINDOW},
};

const LIMIT: usize = 65536;
const HEADER: usize = 28;
const TIMEOUT: Duration = Duration::from_secs(15);
const BACKOFF: Duration = Duration::from_secs(60);

#[repr(C)]
struct Entry {
    kind: u32,
    temperature: f32,
    load: f32,
    name: [u16; 128],
}

#[repr(C)]
pub struct Snapshot {
    failed: u32,
    frequency: f32,
    gpu_temp: f32,
    gpu_load: f32,
    board_temp: f32,
    count: u32,
    entries: [Entry; 256],
}

fn number(data: &[u8], offset: usize, max: f32) -> Result<f32, ()> {
    let value = f32::from_le_bytes(
        data.get(offset..offset + 4)
            .ok_or(())?
            .try_into()
            .map_err(|_| ())?,
    );
    if value == -1.0 || (0.0..=max).contains(&value) {
        Ok(value)
    } else {
        Err(())
    }
}

fn length(data: &[u8]) -> Result<usize, ()> {
    let n = u32::from_le_bytes(data.get(..4).ok_or(())?.try_into().map_err(|_| ())?) as usize;
    if (HEADER..=LIMIT).contains(&n) {
        Ok(n)
    } else {
        Err(())
    }
}

// The caller discards the whole output on error, including partially decoded records.
fn decode(data: &[u8], out: &mut Snapshot) -> Result<(), ()> {
    if length(data)? != data.len() || &data[4..8] != b"TMS1" {
        return Err(());
    }
    out.failed = u32::from_le_bytes(data[8..12].try_into().map_err(|_| ())?);
    if out.failed > 31 {
        return Err(());
    }
    out.frequency = number(data, 12, 20.)?;
    out.gpu_temp = number(data, 16, 300.)?;
    out.gpu_load = number(data, 20, 100.)?;
    out.board_temp = number(data, 24, 300.)?;
    out.count = 0;
    let mut tail = &data[HEADER..];
    while !tail.is_empty() {
        let item = out.entries.get_mut(out.count as usize).ok_or(())?;
        if tail.len() < 10 || !matches!(tail[0], 1 | 4 | 16) || !(1..128).contains(&tail[1]) {
            return Err(());
        }
        item.kind = tail[0].into();
        let n = tail[1] as usize;
        if item.kind == 16 {
            // Extended channels carry the raw value and requested item index.
            item.temperature = f32::from_le_bytes(tail[2..6].try_into().map_err(|_| ())?);
            item.load = number(tail, 6, 127.)?;
            if !item.temperature.is_finite() || item.load < 0. || item.load.fract() != 0. {
                return Err(());
            }
        } else {
            item.temperature = number(tail, 2, 300.)?;
            item.load = number(tail, 6, 100.)?;
        }
        let name = tail.get(10..10 + n * 2).ok_or(())?;
        for (dst, bytes) in item.name.iter_mut().zip(name.as_chunks::<2>().0) {
            *dst = u16::from_le_bytes([bytes[0], bytes[1]]);
            if *dst == 0 {
                return Err(());
            }
        }
        item.name[n] = 0;
        if char::decode_utf16(item.name[..n].iter().copied()).any(|c| c.is_err()) {
            return Err(());
        }
        out.count += 1;
        tail = &tail[10 + n * 2..];
    }
    // Match the ordinal std::map order used by the original sensor menus.
    out.entries[..out.count as usize].sort_unstable_by(|a, b| {
        a.kind.cmp(&b.kind).then_with(|| {
            a.name
                .iter()
                .take_while(|c| **c != 0)
                .cmp(b.name.iter().take_while(|c| **c != 0))
        })
    });
    Ok(())
}

struct Worker {
    child: Child,
    _job: OwnedHandle,
    mask: u8, // zero identifies a manually opened settings or information dialog
    sent: Option<Instant>,
    pending: bool,
    used: usize,
}

impl Drop for Worker {
    fn drop(&mut self) {
        // Closing stdin lets a healthy host call Computer.Close(). The job remains
        // the hard stop if a driver hangs. No waiting during ordinary sampling.
        drop(self.child.stdin.take());
        // SAFETY: the child handle remains valid through the end of this method.
        unsafe { WaitForSingleObject(self.child.as_raw_handle(), 40) };
    }
}

impl Worker {
    fn start(mask: u8, profile: &[u16], editor: Option<(bool, &[u16])>) -> io::Result<Self> {
        let exe = std::env::current_exe()?
            .with_file_name("sensors")
            .join(if editor.is_some() {
                "TrafficMonitor.Options.exe"
            } else {
                "TrafficMonitor.Sensors.exe"
            });
        // The helper waits for its first request before touching any hardware.
        let mut limits = JOBOBJECT_EXTENDED_LIMIT_INFORMATION::default();
        limits.BasicLimitInformation.LimitFlags =
            JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_PROCESS_MEMORY;
        limits.ProcessMemoryLimit = 256 * 1024 * 1024;
        // SAFETY: unnamed job, valid input buffer, handle owned until Worker is dropped.
        let job = unsafe {
            let raw = CreateJobObjectW(null(), null());
            if raw.is_null() {
                return Err(io::Error::last_os_error());
            }
            let job = OwnedHandle::from_raw_handle(raw);
            if SetInformationJobObject(
                raw,
                JobObjectExtendedLimitInformation,
                (&limits as *const JOBOBJECT_EXTENDED_LIMIT_INFORMATION).cast(),
                std::mem::size_of_val(&limits) as u32,
            ) == 0
            {
                return Err(io::Error::last_os_error());
            }
            job
        };
        let mut command = Command::new(&exe);
        if let Some((info, dir)) = editor {
            command
                .arg(if info { "info" } else { "settings" })
                .arg(std::ffi::OsString::from_wide(dir));
        }
        let mut child = command
            .env("TM_SENSOR_ITEMS", std::ffi::OsString::from_wide(profile))
            .current_dir(exe.parent().ok_or(io::ErrorKind::InvalidInput)?)
            .creation_flags(CREATE_NO_WINDOW)
            .stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .stderr(Stdio::null())
            .spawn()?;
        // SAFETY: both handles remain live throughout this call.
        if unsafe { AssignProcessToJobObject(job.as_raw_handle(), child.as_raw_handle()) } == 0 {
            let error = io::Error::last_os_error();
            let _ = child.kill();
            return Err(error);
        }
        if editor.is_some() {
            child
                .stdin
                .as_mut()
                .ok_or(io::ErrorKind::BrokenPipe)?
                .write_all(&[0])?;
        }
        Ok(Self {
            child,
            _job: job,
            mask,
            sent: None,
            pending: false,
            used: 0,
        })
    }

    fn tick(
        &mut self,
        now: Instant,
        request: u8,
        buf: &mut [u8; LIMIT],
        out: &mut Snapshot,
    ) -> Result<i32, i32> {
        let mut updated = 0;
        if self.pending {
            let pipe = self.child.stdout.as_mut().ok_or(-2)?;
            // Bounded non-blocking drain, including frames larger than the OS pipe buffer.
            for _ in 0..16 {
                let mut ready = 0;
                // SAFETY: sole reader, pipe is live and ready points to writable storage.
                if unsafe {
                    PeekNamedPipe(
                        pipe.as_raw_handle(),
                        null_mut(),
                        0,
                        null_mut(),
                        &mut ready,
                        null_mut(),
                    )
                } == 0
                {
                    return Err(-2);
                }
                if ready == 0 {
                    break;
                }
                if ready as usize > LIMIT - self.used {
                    return Err(-3);
                }
                let n = pipe
                    .read(&mut buf[self.used..self.used + ready as usize])
                    .map_err(|_| -2)?;
                if n == 0 {
                    return Err(-2);
                }
                self.used += n;
                if self.used >= 4 && self.used >= length(buf).map_err(|_| -3)? {
                    decode(&buf[..self.used], out).map_err(|_| -3)?;
                    self.pending = false;
                    self.used = 0;
                    updated = 1;
                    break;
                }
            }
            if self.pending && self.sent.is_some_and(|t| now.duration_since(t) >= TIMEOUT) {
                // Never discard unsaved settings just because a dialog is busy.
                return if self.mask == 0 { Ok(-4) } else { Err(-4) };
            }
        }
        if !self.pending && request != 0 {
            self.child
                .stdin
                .as_mut()
                .ok_or(-2)?
                .write_all(&[request])
                .map_err(|_| -2)?;
            self.sent = Some(now);
            self.pending = true;
        }
        Ok(updated)
    }
}

struct State {
    worker: Option<Worker>,
    retry: Option<Instant>,
    buffer: [u8; LIMIT],
}
static STATE: Mutex<State> = Mutex::new(State {
    worker: None,
    retry: None,
    buffer: [0; LIMIT],
});

impl State {
    fn poll(&mut self, mask: u8, now: Instant, out: &mut Snapshot, profile: &[u16]) -> i32 {
        let editing = self.worker.as_ref().is_some_and(|w| w.mask == 0);
        if !editing && (mask == 0 || self.worker.as_ref().is_some_and(|w| w.mask != mask)) {
            self.worker = None;
            self.retry = None;
        }
        if mask == 0 && !editing {
            return 0;
        }
        if self.retry.is_some_and(|t| now < t) {
            return 0;
        }
        if self.worker.is_none() {
            self.retry = Some(now + BACKOFF);
            self.worker = Worker::start(mask, profile, None).ok();
        }
        let Some(worker) = self.worker.as_mut() else {
            return -1;
        };
        self.retry = None;
        let status = match worker.child.try_wait() {
            Ok(None) => worker.tick(now, mask, &mut self.buffer, out),
            _ => Err(-2),
        };
        match status {
            Err(_) if editing => {
                // The final write may race with the user closing the dialog.
                // SAFETY: the borrowed process handle is live.
                unsafe { WaitForSingleObject(worker.child.as_raw_handle(), 40) };
                let saved = matches!(worker.child.try_wait(), Ok(Some(s)) if s.code() == Some(10));
                self.worker = None;
                if saved {
                    2
                } else {
                    3
                }
            }
            Ok(status) => status,
            Err(code) => {
                self.worker = None;
                self.retry = Some(now + BACKOFF);
                code
            }
        }
    }
}

/// Open the original dialogs on demand, in place of the regular sampler.
/// Returns a Windows error code (zero on success).
/// # Safety
/// dir and profile must be valid for dir_len and len UTF-16 units respectively.
#[no_mangle]
pub unsafe extern "C" fn tm_edit(
    info: u32,
    dir: *const u16,
    dir_len: usize,
    profile: *const u16,
    len: usize,
) -> u32 {
    if dir.is_null() || dir_len == 0 || dir_len > 32000 || profile.is_null() || len > 30000 {
        return 87;
    }
    std::panic::catch_unwind(|| {
        let Ok(mut state) = STATE.lock() else {
            return 1;
        };
        if state.worker.as_ref().is_some_and(|w| w.mask == 0) {
            return 0;
        }
        state.worker = None;
        state.retry = None;
        // SAFETY: lengths and pointer validity are part of the caller's contract.
        let dir = unsafe { std::slice::from_raw_parts(dir, dir_len) };
        let profile = unsafe { std::slice::from_raw_parts(profile, len) };
        match Worker::start(0, profile, Some((info != 0, dir))) {
            Ok(worker) => {
                state.worker = Some(worker);
                0
            }
            Err(e) => e.raw_os_error().unwrap_or(1) as u32,
        }
    })
    .unwrap_or(1)
}

/// # Safety
/// out must point to a valid, exclusively borrowed, initialized Snapshot for this call.
/// profile must point to len UTF-16 units for the duration of this call.
#[no_mangle]
pub unsafe extern "C" fn tm_poll(
    mask: u32,
    out: *mut Snapshot,
    profile: *const u16,
    len: usize,
) -> i32 {
    if mask > 31 || out.is_null() || profile.is_null() || len > 30000 {
        return -5;
    }
    std::panic::catch_unwind(|| {
        let mut state = STATE.lock().map_err(|_| -5)?;
        Ok(
            state.poll(mask as u8, Instant::now(), unsafe { &mut *out }, unsafe {
                std::slice::from_raw_parts(profile, len)
            }),
        )
    })
    .unwrap_or(Err(-5))
    .unwrap_or_else(|code| code)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn frame() -> Vec<u8> {
        let mut data = vec![0; HEADER];
        data[0] = HEADER as u8;
        data[4..8].copy_from_slice(b"TMS1");
        data
    }

    fn entry(data: &mut Vec<u8>, kind: u8, name: &str) {
        data.extend([kind, name.encode_utf16().count() as u8]);
        data.extend(50_f32.to_le_bytes());
        data.extend((-1_f32).to_le_bytes());
        for c in name.encode_utf16() {
            data.extend(c.to_le_bytes());
        }
        let size = data.len() as u32;
        data[..4].copy_from_slice(&size.to_le_bytes());
    }

    fn blank() -> Snapshot {
        // SAFETY: a Snapshot consists solely of integers and floats.
        unsafe { std::mem::zeroed() }
    }

    #[test]
    fn abi_and_sensor_order() {
        assert_eq!(size_of::<Entry>(), 268);
        assert_eq!(size_of::<Snapshot>(), 68632);
        let mut data = frame();
        entry(&mut data, 4, "硬盘 #1");
        entry(&mut data, 1, "Core 2");
        entry(&mut data, 1, "Core 1");
        let mut out = blank();
        decode(&data, &mut out).unwrap();
        assert_eq!(out.count, 3);
        assert_eq!(out.entries[0].name[5], 49);
        assert_eq!(out.entries[2].kind, 4);
        assert_eq!(out.entries[2].temperature, 50.);
        assert_eq!(out.entries[2].load, -1.);
        decode(&frame(), &mut out).unwrap();
        assert_eq!(out.count, 0);
    }

    #[test]
    fn frame_bounds() {
        let mut data = frame();
        let mut out = blank();
        for _ in 0..256 {
            entry(&mut data, 1, "A");
        }
        decode(&data, &mut out).unwrap();
        for end in 0..data.len() {
            assert!(decode(&data[..end], &mut out).is_err());
        }
        entry(&mut data, 1, "B");
        assert!(decode(&data, &mut out).is_err());
        assert!(length(&65537u32.to_le_bytes()).is_err());
        assert!(length(&27u32.to_le_bytes()).is_err());
    }

    #[test]
    fn reject_invalid_data() {
        let mut out = blank();
        for value in [f32::NAN, f32::INFINITY, -2., 101.] {
            let mut data = frame();
            data[20..24].copy_from_slice(&value.to_le_bytes());
            assert!(decode(&data, &mut out).is_err());
        }
        for (index, value) in [
            (4, 0),
            (8, 32),
            (28, 2),
            (29, 0),
            (29, 128),
            (29, 2),
            (39, 0xd8),
        ] {
            let mut data = frame();
            entry(&mut data, 1, "x");
            data[index] = value;
            assert!(decode(&data, &mut out).is_err());
        }
    }

    #[test]
    fn disabled_and_backoff_never_spawn() {
        let mut out = blank();
        let now = Instant::now();
        let mut state = State {
            worker: None,
            retry: Some(now + BACKOFF),
            buffer: [0; LIMIT],
        };
        assert_eq!(state.poll(15, now, &mut out, &[]), 0);
        assert!(state.worker.is_none());
        assert_eq!(state.poll(0, now, &mut out, &[]), 0);
        assert!(state.retry.is_none() && state.worker.is_none());
    }
}
