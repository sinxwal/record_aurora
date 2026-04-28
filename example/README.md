# record_aurora_example

Manual validation app for the Aurora recorder backend.

What it verifies:

- microphone permission
- supported encoders: `wav`, `aacLc`, `opus`
- input device enumeration
- amplitude updates via `onAmplitudeChanged`
- actual output file path, size, and header signature

The app writes:

- `wav` -> `.wav`
- `aacLc` -> `.aac`
- `opus` -> `.ogg`

Notes:

- This example depends on the local `record` package through `../../record/record`.
- The current goal is file recording validation on Aurora. `startStream()` is not the main scenario in this example.
