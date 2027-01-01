//! What the speakers are playing, as loudness by pitch. The same sums as the
//! shell's own (src/services/audioproviders.cpp), so both look alike.

use std::f64::consts::PI;
use std::time::Instant;

use windows::Win32::Media::Audio::{
    eConsole, eRender, IAudioCaptureClient, IAudioClient, IMMDevice, IMMDeviceEnumerator,
    MMDeviceEnumerator, AUDCLNT_BUFFERFLAGS_SILENT, AUDCLNT_SHAREMODE_SHARED,
    AUDCLNT_STREAMFLAGS_LOOPBACK, WAVEFORMATEX, WAVEFORMATEXTENSIBLE,
};
use windows::Win32::Media::KernelStreaming::WAVE_FORMAT_EXTENSIBLE;
use windows::Win32::Media::Multimedia::{KSDATAFORMAT_SUBTYPE_IEEE_FLOAT, WAVE_FORMAT_IEEE_FLOAT};
use windows::Win32::System::Com::{CoCreateInstance, CoTaskMemFree, CLSCTX_ALL};

const WINDOW: usize = 4096; // samples per spectrum, about 85 ms
const LOWEST: f64 = 45.0;
const HIGHEST: f64 = 14000.0;
const RANGE: f64 = 42.0; // decibels between an empty and a full bar
const SILENCE: f64 = -62.0; // quieter than this is silence

/// In-place radix-2 FFT; the size is a power of two.
fn transform(re: &mut [f64], im: &mut [f64], turns: &[(f64, f64)]) {
    let size = re.len();
    let mut j = 0;
    for i in 1..size {
        let mut bit = size >> 1;
        while j & bit != 0 {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
        if i < j {
            re.swap(i, j);
            im.swap(i, j);
        }
    }
    let mut length = 2;
    while length <= size {
        let stride = size / length;
        for start in (0..size).step_by(length) {
            for i in 0..length / 2 {
                let (c, s) = turns[i * stride];
                let (low, high) = (start + i, start + i + length / 2);
                let (hr, hi) = (re[high] * c - im[high] * s, re[high] * s + im[high] * c);
                re[high] = re[low] - hr;
                im[high] = im[low] - hi;
                re[low] += hr;
                im[low] += hi;
            }
        }
        length <<= 1;
    }
}

/// Turns samples into bars that rise at once and drop as if with weight.
pub struct Spectrum {
    hann: Vec<f64>,
    turns: Vec<(f64, f64)>,
    re: Vec<f64>,
    im: Vec<f64>,
    levels: Vec<f64>,
    heights: Vec<f64>,
    falling: Vec<f64>,
    /// Decibels that fill a bar; follows the music.
    ceiling: f64,
}

impl Spectrum {
    pub fn new() -> Self {
        Self {
            hann: (0..WINDOW)
                .map(|i| 0.5 - 0.5 * (2.0 * PI * i as f64 / (WINDOW - 1) as f64).cos())
                .collect(),
            turns: (0..WINDOW / 2)
                .map(|i| {
                    let angle = -2.0 * PI * i as f64 / WINDOW as f64;
                    (angle.cos(), angle.sin())
                })
                .collect(),
            re: vec![0.0; WINDOW],
            im: vec![0.0; WINDOW],
            levels: Vec::new(),
            heights: Vec::new(),
            falling: Vec::new(),
            ceiling: -30.0,
        }
    }

    /// The last WINDOW samples are `ring`, the oldest at `at`. `dt` seconds
    /// have gone by since the last call.
    pub fn bars(&mut self, ring: &[f64], at: usize, rate: f64, dt: f64, count: usize, out: &mut Vec<f32>) {
        for i in 0..WINDOW {
            self.re[i] = ring[(at + i) % WINDOW] * self.hann[i];
            self.im[i] = 0.0;
        }
        transform(&mut self.re, &mut self.im, &self.turns);
        let (re, im) = (&self.re, &self.im);
        let magnitude = |i: usize| (re[i] * re[i] + im[i] * im[i]).sqrt() / (WINDOW as f64 / 4.0);
        let bins = WINDOW / 2;
        let width = rate / WINDOW as f64;
        let between = |frequency: f64| {
            let bin = (frequency / width).clamp(1.0, (bins - 2) as f64);
            let low = bin as usize;
            magnitude(low) + (magnitude(low + 1) - magnitude(low)) * (bin - low as f64)
        };

        self.levels.resize(count, 0.0);
        self.heights.resize(count, 0.0);
        self.falling.resize(count, 0.0);
        let mut loudest = SILENCE;
        for bar in 0..count {
            // Bars are spaced by pitch, not by frequency. A low one can be
            // narrower than a bin, so read between the bins.
            let from = LOWEST * (HIGHEST / LOWEST).powf(bar as f64 / count as f64);
            let to = LOWEST * (HIGHEST / LOWEST).powf((bar + 1) as f64 / count as f64);
            let mut peak = between(from).max(between(to));
            for i in (from / width) as usize + 1..((to / width) as usize).min(bins) {
                peak = peak.max(magnitude(i));
            }
            // Music carries less energy the higher it goes.
            self.levels[bar] = 20.0 * (peak * ((from * to).sqrt() / 200.0).sqrt() + 1e-9).log10();
            loudest = loudest.max(self.levels[bar]);
        }
        // Up quickly to a louder passage, slowly down to a softer one.
        let pace = if loudest > self.ceiling { 0.05 } else { 2.5 };
        self.ceiling += (loudest - self.ceiling) * (1.0 - (-dt / pace).exp());
        self.ceiling = self.ceiling.max(-38.0);

        for level in &mut self.levels {
            let part = if loudest <= SILENCE {
                0.0
            } else {
                ((*level - (self.ceiling - RANGE)) / RANGE).clamp(0.0, 1.0)
            };
            *level = part.powf(1.4);
        }
        // Each peak carries its neighbours with it, giving hills, not spikes.
        for bar in 1..count {
            self.levels[bar] = self.levels[bar].max(self.levels[bar - 1] * 0.72);
        }
        for bar in (0..count.saturating_sub(1)).rev() {
            self.levels[bar] = self.levels[bar].max(self.levels[bar + 1] * 0.72);
        }

        out.clear();
        for bar in 0..count {
            if self.levels[bar] >= self.heights[bar] {
                self.heights[bar] += (self.levels[bar] - self.heights[bar]) * (1.0 - (-dt / 0.025).exp());
                self.falling[bar] = 0.0;
            } else {
                self.falling[bar] += 4.5 * dt;
                self.heights[bar] = self.levels[bar].max(self.heights[bar] - self.falling[bar] * dt);
            }
            let height = self.heights[bar];
            out.push(if height < 0.004 { 0.0 } else { height as f32 });
        }
    }
}

/// The default output's sound, listened to only while something shows it.
pub struct Loopback {
    devices: Option<IMMDeviceEnumerator>,
    open: Option<(IAudioClient, IAudioCaptureClient)>,
    id: Vec<u16>,
    channels: usize,
    rate: f64,
    ring: Vec<f64>,
    at: usize,
    looked: Option<Instant>,
    heard: Instant,
    spectrum: Spectrum,
}

impl Loopback {
    pub fn new() -> Self {
        // SAFETY: COM is initialised on this thread before this is made.
        let devices = unsafe { CoCreateInstance(&MMDeviceEnumerator, None, CLSCTX_ALL) }.ok();
        Self {
            devices,
            open: None,
            id: Vec::new(),
            channels: 2,
            rate: 48000.0,
            ring: vec![0.0; WINDOW],
            at: 0,
            looked: None,
            heard: Instant::now(),
            spectrum: Spectrum::new(),
        }
    }

    /// Stops listening.
    pub fn close(&mut self) {
        if let Some((client, _)) = self.open.take() {
            // SAFETY: a live client; a failure to stop changes nothing.
            let _ = unsafe { client.Stop() };
            self.ring.fill(0.0);
        }
        self.looked = None;
    }

    pub fn listening(&self) -> bool {
        self.open.is_some()
    }

    /// The bars as they stand now.
    pub fn bars(&mut self, dt: f64, count: usize, out: &mut Vec<f32>) {
        // The default output, again every second: the user may have picked another.
        if self.looked.is_none_or(|at| at.elapsed().as_secs_f64() >= 1.0) {
            self.looked = Some(Instant::now());
            self.follow();
        }
        if self.read() {
            self.heard = Instant::now();
        } else if self.heard.elapsed().as_secs_f64() >= 0.12 {
            // Nothing arrives while nothing plays: let the bars fall.
            self.ring.fill(0.0);
        }
        self.spectrum.bars(&self.ring, self.at, self.rate, dt, count, out);
    }

    fn follow(&mut self) {
        let Some(devices) = &self.devices else { return };
        // SAFETY: COM calls on live interfaces; the id is freed once copied.
        unsafe {
            let Ok(device) = devices.GetDefaultAudioEndpoint(eRender, eConsole) else {
                self.close_stream();
                return;
            };
            let Ok(name) = device.GetId() else { return };
            let id = name.as_wide().to_vec();
            CoTaskMemFree(Some(name.0 as *const _));
            if self.open.is_none() || id != self.id {
                self.close_stream();
                self.id = id;
                self.open_stream(&device);
            }
        }
    }

    fn close_stream(&mut self) {
        if let Some((client, _)) = self.open.take() {
            // SAFETY: as in close().
            let _ = unsafe { client.Stop() };
        }
    }

    /// # Safety
    /// COM must be initialised on this thread.
    unsafe fn open_stream(&mut self, device: &IMMDevice) {
        let Ok(client) = device.Activate::<IAudioClient>(CLSCTX_ALL, None) else {
            return;
        };
        let Ok(format) = client.GetMixFormat() else { return };
        // A packed structure: read by value.
        let basic: WAVEFORMATEX = std::ptr::read_unaligned(format);
        let tag = u32::from(basic.wFormatTag);
        let bits = basic.wBitsPerSample;
        // Shared mode mixes in 32-bit float.
        let floating = bits == 32
            && (tag == WAVE_FORMAT_IEEE_FLOAT
                || (tag == WAVE_FORMAT_EXTENSIBLE && {
                    let long: WAVEFORMATEXTENSIBLE = std::ptr::read_unaligned(format.cast());
                    let kind = long.SubFormat;
                    kind == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT
                }));
        self.channels = usize::from(basic.nChannels).max(1);
        let rate = basic.nSamplesPerSec;
        self.rate = f64::from(rate);
        const BUFFER: i64 = 2_000_000; // 200 ms
        if floating
            && client
                .Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, BUFFER, 0, format, None)
                .is_ok()
        {
            if let Ok(capture) = client.GetService::<IAudioCaptureClient>() {
                if client.Start().is_ok() {
                    self.open = Some((client, capture));
                }
            }
        }
        CoTaskMemFree(Some(format as *const _));
    }

    /// Adds what arrived since the last call to the ring; false if nothing did.
    fn read(&mut self) -> bool {
        let Some((_, capture)) = &self.open else { return false };
        let mut any = false;
        let mut broken = false;
        // SAFETY: each buffer is read for the frames it was given with and
        // handed back before the next is asked for.
        unsafe {
            loop {
                match capture.GetNextPacketSize() {
                    Ok(0) => break,
                    Ok(_) => {}
                    Err(_) => {
                        broken = true;
                        break;
                    }
                }
                let mut data = std::ptr::null_mut();
                let mut frames = 0;
                let mut flags = 0;
                if capture.GetBuffer(&mut data, &mut frames, &mut flags, None, None).is_err() {
                    broken = true;
                    break;
                }
                let silent = flags & AUDCLNT_BUFFERFLAGS_SILENT.0 as u32 != 0;
                let used = self.channels.min(2);
                for frame in 0..frames as usize {
                    let mut sample = 0.0;
                    if !silent && !data.is_null() {
                        let values = data.cast::<f32>().add(frame * self.channels);
                        for channel in 0..used {
                            sample += f64::from(values.add(channel).read_unaligned());
                        }
                        sample /= used as f64;
                    }
                    self.ring[self.at] = sample;
                    self.at = (self.at + 1) % WINDOW;
                }
                if capture.ReleaseBuffer(frames).is_err() {
                    broken = true;
                    break;
                }
                any = true;
            }
        }
        // The device went away: look again at once.
        if broken {
            self.close_stream();
            self.looked = None;
        }
        any
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use windows::Win32::System::Com::{CoInitializeEx, COINIT_MULTITHREADED};

    /// Needs a sound device, so it is run by hand: cargo test -- --ignored
    #[test]
    #[ignore]
    fn the_speakers_can_be_listened_to() {
        // SAFETY: once, on this test's own thread.
        unsafe { CoInitializeEx(None, COINIT_MULTITHREADED) }.ok().unwrap();
        let mut sound = Loopback::new();
        let mut out = Vec::new();
        let mut loudest = 0.0f32;
        for _ in 0..60 {
            sound.bars(0.033, 60, &mut out);
            loudest = out.iter().fold(loudest, |most, &bar| most.max(bar));
            std::thread::sleep(std::time::Duration::from_millis(33));
        }
        assert!(sound.listening(), "the default output did not open");
        println!("loudest bar in two seconds: {loudest:.2}, at {} Hz", sound.rate);
    }

    #[test]
    fn a_tone_raises_the_bars_at_its_pitch_and_silence_lets_them_drop() {
        let rate = 48000.0;
        let ring: Vec<f64> = (0..WINDOW)
            .map(|i| (2.0 * PI * 440.0 * i as f64 / rate).sin() * 0.5)
            .collect();
        let mut spectrum = Spectrum::new();
        let mut out = Vec::new();
        for _ in 0..30 {
            spectrum.bars(&ring, 0, rate, 0.033, 60, &mut out);
        }
        // 440 Hz lies this far along the scale.
        let at = ((440.0f64 / LOWEST).ln() / (HIGHEST / LOWEST).ln() * 60.0) as usize;
        let top = (0..60).max_by(|&a, &b| out[a].total_cmp(&out[b])).unwrap();
        assert!(top.abs_diff(at) <= 1, "loudest bar {top}, tone at {at}");
        assert!(out[top] > 0.9 && out[55] < 0.05, "{out:?}");

        let quiet = vec![0.0; WINDOW];
        for _ in 0..60 {
            spectrum.bars(&quiet, 0, rate, 0.033, 60, &mut out);
        }
        assert!(out.iter().all(|&v| v == 0.0), "{out:?}");
    }
}
