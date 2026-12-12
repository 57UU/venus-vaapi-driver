# venus-vaapi-driver

This fork adapts the [Venus VA-API driver](https://github.com/snowf14k3/venus-vaapi-driver)
to the Xiaomi Mi 8 SE (Sirius, SDM710).

## Sirius

The sirius-distro target `./build.sh vaapi` sets the Meson option
`-Dsirius=true`. It enables HEVC Main and Main10 decode by default and lets
Venus write H.264 and HEVC frames directly into the application's VA surfaces.
The device reports P010 only after the first Main10 access unit. If the
initial DMA-BUF import or format negotiation cannot use the surface layout,
the decoder uses the MMAP copy path. VP8 and VP9 retain the MMAP path for
hidden frames. The probe skips CAMSS nodes when sysfs is available.

After format negotiation, the direct path queues up to four pictures. The
driver checks the slot, timestamp and DMA-BUF on return, and waits before
reading, reusing or exporting a pending picture. Once a client exports a
surface, subsequent writes to that surface complete before vaEndPicture
returns because the client may retain the fd. Set `VENUS_VAAPI_SYNC=1` to
force a single picture in flight while keeping direct capture enabled.

Run `./scripts/test-vaapi.sh` in sirius-distro on the device to compare
hardware and software decode and verify the encoder's visible crop. Set
`VENUS_VAAPI_FORCE_COPY=1` to bypass direct capture, or
`VENUS_VAAPI_EXPERIMENTAL_HEVC_DECODE=0` to disable HEVC decoding per process.

On Debian 13 with kernel 7.3.8-sdm670+, FFmpeg 7.1.6 decoded H.264, HEVC Main
and Main10, VP8 and VP9 Profile 0. Separate H.264, VP8 and HEVC Main encoding
sessions worked. Concurrent hardware transcoding requires the Sirius kernel
fix that schedules both sessions on Venus core 1. With that fix,
`./scripts/test-vaapi.sh --concurrent` in sirius-distro tests all four
H.264/HEVC Main combinations and checks that competing encoders receive
`VA_STATUS_ERROR_HW_BUSY` when the clock budget is exhausted.

## Upstream support on Redmi K20 Pro / Mi 9T Pro (Raphael, SM8150)

| Codec | Decode | Encode |
| --- | --- | --- |
| H.264 8-bit | Baseline, Main, High | Baseline, Main, High |
| HEVC Main 8-bit | Experimental (opt-in) | Available |
| HEVC Main10 | Experimental (opt-in) | Available |
| VP8 | Available | Available |
| VP9 Profile 0 | Available | Not supported |

Raphael hardware tests decoded 45 consecutive HEVC Main and Main10 frames
pixel-identically to software. Main10 uses P010 surfaces. To expose HEVC
hardware decoding for one process, set
`VENUS_VAAPI_EXPERIMENTAL_HEVC_DECODE=1`. On the tested Raphael 7.1 kernel,
after an HEVC hardware decode session, Venus encoding can fail until reboot,
so HEVC decoding stays disabled by default. Encoding supports I/P frames;
B-frame encoding and VP9 encoding are not implemented. The driver supports
DMA-BUF export. FFmpeg may align a 1080-high HEVC encoding context to 1088
coded lines; clients should present the visible height.

## Install

On Debian 13:

```bash
sudo apt install build-essential meson ninja-build pkg-config libva-dev libdrm-dev vainfo
./scripts/install.sh
LIBVA_DRIVER_NAME=venus vainfo --display drm --device /dev/dri/renderD128
```

Licensed under MIT.
