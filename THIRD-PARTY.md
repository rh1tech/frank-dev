# What frank-dev's firmware is made of

frank-dev's own code is GPL-3.0-or-later (`LICENSE`). Built into the firmware with it:

| Part | Authors | Licence | Text |
|---|---|---|---|
| [TinyCC](https://bellard.org/tcc/) 0.9.27, its Thumb-2 back end, pico-mm's host | Fabrice Bellard and contributors; Erlend J. Sveen; DnCraptor | LGPL-2.1-or-later | `third_party/tcc/COPYING` |
| [Lua](https://www.lua.org) 5.4 | Lua.org, PUC-Rio | MIT | `third_party/lua/lua.h` (end) |
| PicoMite's `loader/pmimg.h`, `pmdouble.h` (the `.app` format) | Peter Mather | MIT | `third_party/picomite/LICENSE` |
| [cJSON](https://github.com/DaveGamble/cJSON) | Dave Gamble and cJSON contributors | MIT | `third_party/cjson/LICENSE` |
| [stb_image](https://github.com/nothings/stb) | Sean Barrett | public domain (or MIT) | in the file |
| [picojpeg](https://github.com/richgel999/picojpeg) | Rich Geldreich | public domain | in the file |
| [dr_mp3, dr_flac, dr_wav](https://github.com/mackron/dr_libs) | David Reid | public domain (or MIT-0) | in the files |
| [HxCMod](https://github.com/jfdelnero/HxCModPlayer) | Jean-François Del Nero | public domain | `third_party/media/LICENSE.hxcmod` |
| [tiny-regex-c](https://github.com/kokke/tiny-regex-c) | kokke | public domain (Unlicense) | `third_party/regex/LICENSE` |
| Terminus, Fira Mono (the screen font) | Dimitar Zhekov; Carrois Apostrophe and Mozilla | SIL OFL 1.1 | `fonts/OFL-*.txt` |
| [frank-sdk](https://github.com/rh1tech/frank-sdk) (board code; its third-party parts are listed in its LICENSE) | Mikhail Matveev and others | MIT | `frank-sdk/LICENSE` |
| [Pico SDK](https://github.com/raspberrypi/pico-sdk) | Raspberry Pi Ltd | BSD-3-Clause | the SDK's `LICENSE.TXT` |

The date from NTP's seconds uses Howard Hinnant's `days_from_civil`, backwards (public domain).
gcc 2.95.3's compiler proper (`third_party/gcc-2.95.3`, GPL-2.0-or-later, `COPYING`) is not in the firmware: it runs
as a program from the card. `./release.sh` puts this file and the licence texts beside the release images, in
`release/licences/`.
