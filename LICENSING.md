# Licensing

pxs-av is **dual-licensed**, like pxs-core. Each file is available, at your choice, under:

1. the **GNU Affero General Public License, version 3** ([LICENSE](LICENSE)); or
2. a **commercial licence**, granted by the copyright holder under a separate written agreement, for use where the AGPL's
   terms do not fit.

The SPDX expression of every file is `AGPL-3.0-only OR LicenseRef-PixelStereo-Commercial`. Nothing in this repository
grants a commercial licence until a written agreement is signed. Contributions are accepted only with the right for the
copyright holder to relicense them (see pxs-core's CONTRIBUTING.md). Pixel Stereo's own applications are published by
the copyright holder, who is not bound by the licence of their own code.

## Third-party code and runtimes

| Component | Licence | How it is used |
| --- | --- | --- |
| miniaudio (`third_party/miniaudio`) | Public domain or MIT-0 | submodule, compiled in |
| Syphon (`third_party/syphon`) | BSD 3-Clause | submodule, compiled in on macOS: reproduce its notice in binary distributions |
| Spout2 (`third_party/spout2`) | BSD 2-Clause | submodule, compiled in on Windows: reproduce its notice in binary distributions |
| OMT: libomt, libomtnet, libvmx | MIT | not in this repository; loaded at run time, built by `scripts/build_omt.py` |
| NDI runtime | NDI SDK License Agreement (proprietary) | not in this repository; loaded at run time |
| DeckLink SDK headers | Boost Software License 1.0 | not in this repository yet (see README, to do) |
| Desktop Video (DeckLink driver) | Blackmagic Design EULA (proprietary) | not distributed; installed by the user |

`src/ndi_abi.h` and `src/omt_abi.h` declare again the few structures and constants pxs-av calls, from headers published
under the MIT license (Copyright Vizrt NDI AB; Copyright Open Media Transport Contributors).

### NDI

NDI® is a registered trademark of Vizrt NDI AB (<https://ndi.video>). The NDI **headers** are MIT licensed; the
**runtime library** is not. An application that ships the runtime accepts the NDI SDK License Agreement and must pass
its terms on to its users, ship the library's third-party licences beside it and follow NDI's branding rules.

## Open question for the copyright holder

The AGPL does not by itself allow combining the code with a proprietary library such as the NDI runtime or the DeckLink
driver, even loaded at run time. This does not concern Pixel Stereo's own applications or commercial licensees, but a
third party using pxs-av under the AGPL may need an **additional permission** (AGPL section 7) for those libraries. None
is granted today: whether to add one is the copyright holder's decision, preferably after legal advice.
