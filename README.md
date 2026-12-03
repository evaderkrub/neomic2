# MIC 2 Studio

A native Windows x64 recording desk for the Intrepid neoVI MIC 2. Press the pendant button once to save a timed voice annotation. The microphone waveform, spectrogram and GPS receiver stay visible while you work.

[neoVI MIC 2 product page at Intrepid Control Systems](https://intrepidcs.com/products/accessories/neovi-mic-2/) · [MIC 2 Studio on GitHub](https://github.com/evaderkrub/neomic2)

![MIC 2 Studio recording a voice annotation with a live waveform, spectrogram and GPS satellite view. The coordinates are obscured.](docs/screenshot.png)

## Record an annotation

1. Connect one MIC 2 and launch `neomic2.exe`. The Pendant panel shows its serial number and trigger state. **LIVE INPUT** appears when the microphone opens.
2. Set **Duration** (1–120 seconds) and **Format** beside the record button. WAV saves the original PCM samples. MP3 and Ogg Vorbis produce smaller, lossy files. Studio starts with 10 seconds and WAV, then remembers your choices.
3. Press the physical trigger or click **Record annotation**. Studio’s red **REC** dot flashes once per second during the take. The pendant beeps once when the recording has been saved. Holding the button produces one clip. Presses during that clip are ignored.
4. In **Pendant → Audio output**, choose your speakers and click **Test** to hear a short tone. **System default** follows Windows. The volume slider adjusts Studio playback from 0% to 200% and the app remembers both settings. Click **Play** beside a saved take to listen, or **Stop** to end playback. Studio lists earlier takes when it reopens.

Recordings use 48 kHz mono audio and are saved in `recordings/` beside the executable. All three formats embed a comment with the trigger source and the GPS position at the start of the take when a fix was available. A missing fix is recorded explicitly. Closing Studio or losing the audio input during a take saves the samples received. A failed write keeps the audio in memory and offers a retry.

Click **Open in Google Maps** under Navigation for the live fix. In the annotation list, the **Google Maps** link opens that recording’s saved position, including locations in older Studio WAVs. Each link opens in your default browser when clicked.

## Monitor the pendant

The waveform shows the last three seconds. Display gain adjusts to quiet audio and preserves the original samples in the WAV. The spectrogram uses a 512-sample Hann-windowed FFT. Frequency increases from bottom to top. Peak and RMS levels use dBFS.

The navigation panel reports receiver port, UTC, latitude, longitude, altitude and satellite counts. The sky view plots reported azimuth and elevation. The GPS light follows the current fix. **Test light** briefly reverses it and **Beep** pulses the buzzer. USB link and recording are hardware indicators. Live monitoring keeps the audio stream active between annotations. [Intrepid MIC 2 interface](https://github.com/intrepidcs/mic2) · [Hardware guide](https://guide.intrepidcs.com/docs/neoVI-MIC2/A-Tour-of-neoVI-MIC-2.html)

Studio finds the audio endpoint, GPIO controller and optional u-blox receiver under the same USB hub. It opens the controller by serial number and discovers the receiver's COM port. A pendant without GPS can still record audio. Windows needs a working MIC 2/FTDI device driver and microphone access for desktop apps.

**View** contains themes, docking layout and interface scaling from 70% to 200%. Ctrl+mouse wheel also changes scale. F1 opens the modal About box. The executable's directory must be writable for settings and recordings.

## Portable release

Copy the whole `portable/neomic2/` folder to a Windows x64 PC and launch `neomic2.exe`. The application statically links its recording and playback codecs through libsndfile, along with SDL3, Dear ImGui, FTDI D2XX and the Microsoft C runtime. Fonts and notices are staged under `assets/`.

## Build and test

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
| `src/platform/` | Windows hardware interfaces, frame loop, audio codecs and storage |
| `src/ui/` | Instrument panels, dialogs and themes |
| `tests/` | Model, UI and hardware checks |
| `assets/` | Fonts, icons and licenses |

[MIT License](LICENSE). Third-party components retain their own licenses in `assets/licenses/`.
