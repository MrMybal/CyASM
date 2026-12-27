---
id: files
title: Read and write .cyasm files
description: Keep recording credits and handle a refused model without losing the previous one.
section: Reference
order: 8
revision: 1
---

## Describe the source {#metadata}

A `cyasm::Model` contains UTF-8 metadata and a shared, immutable `sound`. Specify `--name`, `--origin` and `--licence` when analyzing a recording. The origin defaults to the input filenames. Conversion also accepts `--origin` and `--licence`. An empty license means the terms are unknown.

Use the actual terms of the recordings. A model can contain the start of a recording, so check the source permissions before sharing it.

## Exchange bytes {#buffers}

The host opens and saves files. Outside the callback, use `readModel(bytes, model)` to validate a complete buffer. To serialize a successfully loaded model, supply an output vector.

```cpp
std::vector<std::byte> bytes;
const auto status = cyasm::writeModel(model.info, *model.sound, bytes);
```

Write the bytes only after `Status::ok`. By default, tables are packed only when the values can be reconstructed exactly. Pass `{.rounded = true}` as a fourth argument to allow rounding. Failed reads and writes leave the destination untouched.

## Diagnose a failed read {#errors}

Format version 1 starts with a 24-byte header containing the signature, version, byte count and CRC-32. Use `cyasm::readErrorText(status)` for a readable explanation.

| Status | What to check |
| --- | --- |
| `unsupported_format` | Confirm the signature. A `.cysound` needs [conversion](doc:compare#convert). |
| `incompatible_version` | Open the file with a reader for its version. Keep the original header intact. |
| `end_of_stream` | Read the entire file or obtain a complete copy. |
| `io_error` | Check the length and integrity of the transfer. |
| `invalid_argument` | The model data cannot be played. Rebuild it from the original notes. |
| `allocation_failed` | Free memory on the control side before loading again. |

Keep playing the current instrument until a replacement has been read successfully. Then [choose how to switch models](doc:controls#replace).
