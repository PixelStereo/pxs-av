# Licensing

pxs-av is **dual-licensed**, like pxs-core. Each file is available, at your choice, under:

1. the **GNU Affero General Public License, version 3** ([LICENSE](LICENSE)); or
2. a **commercial licence**, granted by the copyright holder under a separate written agreement, for use where the AGPL's
   terms do not fit.

The AGPL comes with an [additional permission](LICENSE-EXCEPTION.md) (section 7) to combine pxs-av with the NDI runtime
and the DeckLink driver and SDK.

The SPDX expression of every file is `AGPL-3.0-only OR LicenseRef-PixelStereo-Commercial`. Nothing in this repository
grants a commercial licence until a written agreement is signed. Contributions are accepted only with the right for the
copyright holder to relicense them (see [CONTRIBUTING.md](CONTRIBUTING.md)). Pixel Stereo's own applications are published by
the copyright holder, who is not bound by the licence of their own code.

## Third-party code and runtimes

| Component | Licence | How it is used |
| --- | --- | --- |
| miniaudio (`third_party/miniaudio`) | Public domain or MIT-0 | submodule, compiled in |
| Syphon (`third_party/syphon`) | BSD 3-Clause | submodule, compiled in on macOS: reproduce its notice in binary distributions |
| Spout2 (`third_party/spout2`) | BSD 2-Clause | submodule, compiled in on Windows: reproduce its notice in binary distributions |
| OMT: libomt, libomtnet, libvmx | MIT | not in this repository; loaded at run time, built by `scripts/build_omt.py` |
| NDI runtime | NDI SDK License Agreement (proprietary) | not in this repository; loaded at run time |
| DeckLink SDK headers (`third_party/decklink`) | Boost Software License 1.0 | in the tree, compiled in |
| Desktop Video (DeckLink driver) | Blackmagic Design EULA (proprietary) | not distributed; installed by the user |

`src/ndi_abi.h` and `src/omt_abi.h` declare again the few structures and constants pxs-av calls, from headers published
under the MIT license (Copyright Vizrt NDI AB; Copyright Open Media Transport Contributors).

### NDI

NDI® is a registered trademark of Vizrt NDI AB (<https://ndi.video>). The NDI **headers** are MIT licensed; the
**runtime library** is not. An application that ships the runtime accepts the NDI SDK License Agreement and must pass
its terms on to its users, ship the library's third-party licences beside it and follow NDI's branding rules.

## Distributing an application

Under either licence, a binary that contains pxs-av must carry the notices of what is compiled into it:
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). A runtime you ship beside it brings its own terms: the NDI SDK License
Agreement for the NDI runtime, the MIT texts `scripts/build_omt.py` writes for OMT.

*This page describes intent; it is not legal advice. Have it reviewed before relying on it commercially.*
