# junuobase

Business agnostic helpers shared by the wechatmsgdump modules. One build
artifact: `junuobase.dll`.

## Layers

| Layer    | Namespace prefix | Depends on        | Can be used by          |
| -------- | ---------------- | ----------------- | ----------------------- |
| `core`   | `junuo::base::*` | Win32 API         | any module              |
| `qt`     | `junuo::qt::*`   | QtCore, core      | msgcore, msgui, app     |
| `qt_gui` | `junuo::qt::*`   | QtGui, qt         | msgui, app              |

`core` never includes a Qt header; the Qt helpers may reuse core utilities but
never the other way around. There is exactly one target, so consumers link one
import library and ship one DLL next to the executable.

## Organization

The declarations live next to their implementation. `include/junuobase/` holds
only thin pointer headers, so consumers keep a stable include name while the
real layout stays with the code:

```
include/junuobase/
  junuobase.h   -> ../../src/junuobase/junuobase.h   umbrella (core + qt + qt_gui)
  core.h        -> ../../src/junuobase/core.h        Win32 layer
  qt.h          -> ../../src/junuobase/qt.h          QtCore layer
  qt_gui.h      -> ../../src/junuobase/qt_gui.h      QtGui layer

src/junuobase/
  export.h             JUNUOBASE_API
  core.h               process discovery, module info, injection, memory, threads,
                       local IPC security, encoding conversion and hex
  qt.h                 display formatting, output files / mapping, AES-256-CBC,
                       zstd / lz4 / protobuf
  qt_gui.h             rounded images and avatars
```

Each header is one coherent contract for its layer; adding an operation does
not require a new header. Stateful types use pimpl (`ThreadSuspender`,
`LocalSecurity`, `Aes256CbcDecryptor`) so the ABI stays stable while the
implementation grows. Stateless helpers are free functions in a domain
namespace (`junuo::base::text`, `junuo::qt::codec`, ...) instead of god classes,
which keeps call sites explicit.

## Conventions

- Error handling: queries return an empty value / `false`; operations that need
  a diagnostic take `std::string* errorMessage` (UTF-8) or `QString*`. No
  exceptions cross the DLL boundary.
- Inputs are `std::string_view` / `std::span` / `const&`; ownership is never
  transferred.
- Decoders and scanners are bounded (`maxCount`, 64 MiB decoded ceiling) so
  corrupt or hostile input cannot exhaust memory.
- Thread safety: stateless helpers are reentrant; `ThreadSuspender` and
  `FileMapper` are single-owner objects.
- ABI: consumers must use the same MSVC toolchain and runtime (`/MD`) as the
  DLL. `wechathook` is the one exception: it is injected into a third-party
  process, so it stays dependency free (`/MT`, no Qt, no junuobase) on purpose.

## Consumers

`msgcore`, `msgui` and `app` link `junuobase` and use it for process
introspection, string conversion, crypto, codecs, file mapping, text
formatting and avatar rounding.