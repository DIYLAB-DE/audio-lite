# Licenses and attribution

[Home](../README.md) · [Documentation](README.md) · [Upstream differences](UPSTREAM.md) · [Provenance](PROVENANCE.md)

audio-lite is a modified version of ESP32-audioI2S 3.4.7 by **Wolle / schreibfaul1**. The inherited project license is [GNU GPL version 3](../LICENSE). The manifest's inherited `GPL-3.0` declaration does not replace component-specific terms or notices.

| Component | Recorded origin and terms | Included text |
| --- | --- | --- |
| Audio framework, FLAC and WAV | ESP32-audioI2S and local development, GPL-3.0 as recorded by the source project. | [GPLv3](../LICENSE) |
| AAC / FAAD2 | M. Bakker and Nero AG, GPL-2.0-or-later according to the source headers. | [GPLv2](../LICENSES/GPL-2.txt) |
| Vorbis | Xiph.Org Foundation, BSD terms in source headers and the included notice. | [Xiph COPYING](../LICENSES/Xiph-Vorbis-COPYING.txt) |
| MP3 / Helix | Documented import through ESP32-audioI2S, with original RealNetworks notices and the qualification below. | [Helix notice](../LICENSES/Helix-LICENSE.txt), [RPSL](../LICENSES/Helix-RPSL.txt), [RCSL](../LICENSES/Helix-RCSL.txt) |
| Picardio mixer | Development within the source project's GPL-3.0 audio-lite copy. | [GPLv3](../LICENSE) |
| New standalone example source files | Own audio-lite project code, explicitly GPL-3.0-only. No media files are bundled. | [GPLv3](../LICENSE) |

The five texts in `LICENSES/` were copied unchanged from the recorded CrowPanelS3 source revision. Original copyright and license headers remain in the source files. These notices have not been translated or replaced.

## Already documented Helix source chain

The retained upstream references are:

- Helix MP3 import into ESP32-audioI2S on 15 January 2019, commit [`2d96710`](https://github.com/schreibfaul1/ESP32-audioI2S/commit/2d96710ebfd1e80899bee8aaae1edb6e9d45b98e).
- The upstream GPLv3 license added on 5 September 2019, commit [`2e43c40`](https://github.com/schreibfaul1/ESP32-audioI2S/blob/2e43c4089fd571d776e95d2a9f625eb4d7a80e16/LICENSE), with the maintainer's [issue confirmation](https://github.com/schreibfaul1/ESP32-audioI2S/issues/5#issuecomment-528328654).
- The Helix reference in the [MP3 decoder header at the 3.4.7 baseline](https://github.com/schreibfaul1/ESP32-audioI2S/blob/59bf36b214580ad2d1157748cd0268c9376d6640/src/mp3_decoder/mp3_decoder.h).

## Retained licensing qualification

The source documentation distinguishes provenance from a remaining licensing question. It did not conclusively establish the precise applicability of the original RealNetworks terms to the imported decoder or an additional GPL licensing option for those components. According to the source documentation, the separate Helix texts came from `earlephilhower/ESP8266Audio`, directory `src/libhelix-mp3`, with RealNetworks 1995–2004 notices and RPSL/RCSL references.

That qualification is retained unchanged. It is neither a new provenance gap nor evidence of a license violation. No new legal assessment was performed during consolidation or this documentation review.
