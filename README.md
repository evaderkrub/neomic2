# MIC 2 Studio

A native Windows, Linux and macOS recording desk for the Intrepid neoVI MIC 2. Press the pendant button once to save a timed voice annotation. The microphone waveform, spectrogram and GPS receiver stay visible while you work.

[neoVI MIC 2 product page at Intrepid Control Systems](https://intrepidcs.com/products/accessories/neovi-mic-2/) · [MIC 2 Studio on GitHub](https://github.com/evaderkrub/neomic2)

![MIC 2 Studio recording a voice annotation with a live waveform, spectrogram and GPS satellite view. The coordinates are obscured.](docs/screenshot.png)

## Get started

| Platform | Build from the repository root | Launch the release build |
| --- | --- | --- |
| Linux (Debian 13 or Ubuntu 24.04+) | Run `sudo ./tools/linux/setup.sh` once for dependencies and USB permissions, then run `./build.sh` as your desktop user. | Run `./run.sh` from the checkout. |
| macOS (Apple Silicon or Intel) | Install the [macOS build dependencies](#macos), then run `./build.sh`. | Run `./run.sh` from the checkout or open `MIC 2 Studio.app` in Finder. |
| Windows x64 | Run `.\build.ps1` from PowerShell with the Visual Studio C++ tools installed. | Open `neomic2.exe` in the staged `portable/neomic2/` folder. |

The build scripts run the automated tests. The app can open without a pendant. Connect one to capture microphone audio, use its trigger and buzzer, or read a GPS fix on a GPS-equipped model. Platform instructions cover [Linux device access](#linux), [macOS microphone permissions](#macos) and the [Windows build](#windows).

## Record an annotation

1. Connect one MIC 2 and launch `neomic2.exe` on Windows or `./run.sh` on Linux/macOS. The Pendant panel shows its serial number and trigger state. **LIVE INPUT** appears when the microphone opens.
2. Set **Duration** (1–120 seconds) and **Format** beside the record button. WAV saves the original PCM samples. MP3 and Ogg Vorbis produce smaller, lossy files. Studio starts with 10 seconds and WAV, then remembers your choices.
3. Press the physical trigger or click **Record annotation**. Studio’s red **REC** dot flashes once per second during the take. The pendant beeps once when the recording has been saved. Holding the button produces one clip. Presses during that clip are ignored.
4. In **Pendant → Audio output**, choose your speakers and click **Test** to hear a short tone. **System default** follows your desktop’s audio output. The volume slider adjusts Studio playback from 0% to 200% and the app remembers both settings. Click **Play** beside a saved take to listen, or **Stop** to end playback. Studio lists earlier takes when it reopens.

Recordings use 48 kHz mono audio and are saved in `recordings/` beside the executable on Windows/Linux. On macOS, recordings and settings live in `~/Library/Application Support/Intrepid/MIC 2 Studio/`. All three formats embed a comment with the trigger source and the GPS position at the start of the take when a fix was available. A missing fix is recorded explicitly. Closing Studio or losing the audio input during a take saves the samples received. A failed write keeps the audio in memory and offers a retry.

Click **Open in Google Maps** under Navigation for the live fix. In the annotation list, the **Google Maps** link opens that recording’s saved position, including locations in older Studio WAVs. Each link opens in your default browser when clicked.

## Monitor the pendant

The waveform shows the last three seconds. Display gain adjusts to quiet audio and preserves the original samples in the WAV. The spectrogram uses a 512-sample Hann-windowed FFT. Frequency increases from bottom to top. Peak and RMS levels use dBFS.

The navigation panel reports receiver port, UTC, latitude, longitude, altitude and satellite counts. The sky view plots reported azimuth and elevation. The GPS light follows the current fix. **Test light** briefly reverses it and **Beep** pulses the buzzer. USB link and recording are hardware indicators. Live monitoring keeps the audio stream active between annotations. [Intrepid MIC 2 interface](https://github.com/intrepidcs/mic2) · [Hardware guide](https://guide.intrepidcs.com/docs/neoVI-MIC2/A-Tour-of-neoVI-MIC-2.html)

Studio finds the audio endpoint, GPIO controller and optional u-blox receiver under the same USB hub. It opens the controller by serial number and discovers the receiver’s serial port. A pendant without GPS can still record audio. Windows needs a working MIC 2/FTDI device driver and microphone access for desktop apps.

**View** contains themes, docking layout and interface scaling from 70% to 200%. Ctrl+mouse wheel also changes scale. F1 opens the modal About box. On Windows/Linux, the executable's directory must be writable for settings and recordings.

## Portable Windows release

Copy the whole `portable/neomic2/` folder to a Windows x64 PC and launch `neomic2.exe`. The application statically links its recording and playback codecs through libsndfile, along with SDL3, Dear ImGui, FTDI D2XX and the Microsoft C runtime. Fonts and notices are staged under `assets/`.

## Build and test

### Linux

Use a current Linux desktop with GCC 13 or later (C++20 `std::format`), CMake 3.24+, Ninja, libsndfile 1.1+ with MP3/Vorbis support, libftdi1 1.5+, PulseAudio and ALSA development libraries. Wayland and X11 are supported. On Debian 13 or Ubuntu 24.04+, install dependencies and device permissions once:

```bash
sudo ./tools/linux/setup.sh
```

The script installs development packages and udev rules granting the active desktop user access to the pendant GPIO and GPS. Reconnect the MIC 2 if necessary. For other distributions, install equivalent packages and copy `tools/linux/70-neomic2.rules` into `/etc/udev/rules.d/`, then reload udev rules and reconnect. Headless users need equivalent USB/serial permissions through their system administrator; the desktop `uaccess` rules rely on an active local login.

```bash
./build.sh
./run.sh
```

Release output is in `~/buildfiles/<project folder>/release/portable/neomic2/`. `./build.sh debug` builds and tests the debug configuration. The existing `release-unix` and `debug-unix` CMake presets also work directly. Builds download the pinned SDL and ImGui sources. With no display session, the build script runs UI checks using SDL’s dummy video and software renderer.

To run the Linux build on another compatible machine, copy the entire staged `portable/neomic2/` folder and launch `./neomic2` inside it. The destination needs compatible system libraries for libsndfile, libftdi1, PulseAudio and ALSA, along with USB and serial permissions for the pendant. Keep the folder writable for settings and recordings.

Audio runs through PulseAudio (including PipeWire’s PulseAudio service), with ALSA as a fallback. Studio identifies the MIC 2’s ALSA card through sysfs, then matches its recording endpoint. Enable the pendant’s input profile in your desktop sound settings if it reports no microphone. Connect one pendant at a time so Studio can identify its input.

The GPIO driver temporarily detaches only the pendant’s FTDI serial interface and reattaches it on close. Do not unload the system-wide `ftdi_sio` driver. GPS uses the kernel `cdc_acm` driver, usually `/dev/ttyACM0`. The UI reports serial access errors. With Studio closed and the GPS-equipped pendant connected, run:

```bash
"$HOME/buildfiles/$(basename "$PWD")/release/hardware_check"
```

Run the command from the repository root. It checks live microphone capture, NMEA reception, GPIO light and buzzer feedback, and WAV/MP3/Ogg round trips. It briefly flashes the GPS light and sounds the buzzer. A sky fix is optional. Pass `--no-gps` for a pendant without a GPS receiver. The five automated Linux suites cover the application model, recording storage, Linux device handling, application startup and the ImGui interface.

### macOS

Install the Xcode Command Line Tools with `xcode-select --install`. With Homebrew available, run these commands from the repository root.

```bash
brew install cmake ninja pkg-config libsndfile libftdi
./build.sh
./run.sh
```

The release build creates `~/buildfiles/<project folder>/release/portable/neomic2/MIC 2 Studio.app` for the Mac’s own architecture and signs it locally with an ad hoc signature. The bundle loads libsndfile and libftdi from Homebrew at runtime. To use Studio on another Mac, build it there with those dependencies installed. Use `./build.sh debug` for a debug build.

Allow microphone access when prompted. If access was denied, enable **MIC 2 Studio** in **System Settings → Privacy & Security → Microphone**. Click **Open folder** in Session annotations to see your audio files in Finder. Studio saves them in `~/Library/Application Support/Intrepid/MIC 2 Studio/recordings/` and keeps settings and layout files in the parent folder.

The five automated suites cover the application model, recording storage, macOS device matching and GPS serial I/O, application startup, and the ImGui interface. They can run without a pendant.

For a hardware check, connect one MIC 2 and close Studio so the checker can open its controller and microphone. Studio pairs the Core Audio input and optional GPS receiver with the pendant through the USB registry. The GPS receiver uses a `/dev/cu.*` serial port. Run the checker from the repository root, adding `--no-gps` for a model without GPS.

```bash
"$HOME/buildfiles/$(basename "$PWD")/release/hardware_check"
```

### Windows

Use Visual Studio with the C++ workload, CMake 3.24 or later, Ninja and vcpkg. The build finds Visual Studio’s bundled vcpkg or a checkout specified by `VCPKG_ROOT`. The first configure builds the pinned `vcpkg.json` dependencies using the static Windows x64 triplet. The application uses the [C++20 SDL3 and docking ImGui template](https://github.com/evaderkrub/davecpptemplate).

```powershell
./build.ps1
```

Release output goes to `C:/buildfiles/<project folder>/release/`. The script runs the console model tests, a staged application smoke test and the Dear ImGui Test Engine suite. The UI tests drive the format selector, save, reopen and play recordings, and check live and saved map links, scaling, themes, docking and modal dialogs. Synthetic microphone input is confined to the test binary.

With Studio closed and a GPS-equipped pendant connected, run the optional hardware check from the release build directory.

```powershell
./hardware_check.exe
```

It samples the trigger pin, pulses the buzzer and GPS light, reads back their pins, receives NMEA, and checks the same microphone take in WAV, MP3 and Ogg. A sky fix is optional. Temporary recordings are removed afterward.

## Source layout

| Directory | Contents |
| --- | --- |
| `src/app/` | Capture timing, waveform, FFT, GPS decoding, recording metadata and settings |
| `src/platform/` | Windows/Linux/macOS hardware interfaces, frame loop, audio codecs and storage |
| `src/ui/` | Instrument panels, dialogs and themes |
| `tests/` | Model, UI and hardware checks |
| `assets/` | Fonts, icons and licenses |

[MIT License](LICENSE). Third-party components retain their own licenses in `assets/licenses/`.
