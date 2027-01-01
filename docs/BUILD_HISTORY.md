# Build history

All work was done between 2026-12-28 and 2027-01-01. "Confirmed" means seen working on a PS5; "not installed" builds were replaced by the next one before anyone ran them.

There was no separate test 3 build.

| Build | What changed | Result |
|---|---|---|
| test1 | First complete build | Crashed at launch |
| test2 | Log output, crash reporter, driver settings | First pictures; then the real game ran with prepared data |
| test4 | Clock and file-search fixes | Replaced by test 5 |
| test5 | Memory log; first run with the optional HD menus and Link model | About 60 pictures a second, with drops |
| test6 | Right-stick camera, minimap at HUD size | Replaced by test 7 |
| test7 | Measured the tall grass | High setting: 14 to 15 ms of GPU time per picture |
| test8 | Reporter for long waits | Found the slow reading of grass files |
| test9 | Grass files read in large blocks | Intro wait gone |
| test10 | Return to the title screen, Quit fix | Worked; showed the fade and menu faults below |
| test11 | Texture border fix, cheats | Not installed |
| test12 | New title ID PPSA83151, name and pictures | Not installed |
| test13 | First try at the lit edges | Not installed |
| test14 | File screen fades over the whole picture | Not installed |
| test15 | Menu pages change without wrong pictures | Installed |
| test16 | Link stands on the file screen | Menus confirmed; file-screen fades still wrong |
| test17 | File-screen fades reworked | After Start correct |
| test18 | Game-mode screen closes cleanly | Confirmed, apart from one picture |
| test19 | That last picture | Confirmed in test 20 |
| test20 | Item pictures move with their buttons; no tall grass | Installed |
| test21 | Save page edges, Create hint, song names, water | Not installed |
| test22 | Problem reports | Confirmed; water confirmed |
| oot-v0.9.0 | v0.9.0: first build from the public source, with problem reports covering the full last minute | First public version. Started on a PS5; save, area changes and the report worked |

## Program files
SHA-256 of `eboot.bin` in each build. Only the published files are kept.

| Build | Made | SHA-256 |
|---|---|---|
| test1 | 2026-12-28 | `4aa4c68fd985274427b355e6cc2904fc547477753c468382aa3a9e065cefe4df` |
| test2 | 2026-12-28 | `207bf19213c0faf1748c8693ca7d38bc2f9419f6600b4fe7d71f48c45e669fb5` |
| test4 | 2026-12-28 | `7ce8020ef1a2faa9a4ac11ddb8c365e8e22be824d37954e2e748367025da0a17` |
| test5 | 2026-12-28 | `9e20067ee6a67e98a8801d166800c1c348058dc589c51d65eee8322d61490669` |
| test6 | 2026-12-28 | `8e90b93c54f65101a8685f0a5bf821e2fba5dd6a5c9424d8b6d3f77e81e3bbe7` |
| test7 | 2026-12-28 | `10085675bc44c311413aa4a8a5b0bdc039ef09eef1e498093817dcc4a24c2ecf` |
| test8 | 2026-12-28 | `37962b812b2640ec96ca73c024aad82ccd363f6fb8b337d9f5ea9100f41ed7fe` |
| test9 | 2026-12-28 | `75d88f84d2999c545200c50476e6045db71b1fe812031346230a2d82a5f1ba51` |
| test10 | 2026-12-29 | `8cca2ab739f2e78cb2c1e114275b822bf600545198ee307fe3a6e80243f9c805` |
| test11 | 2026-12-30 | `bd4e093f4d01d09497bc87ed8a3239c858c50fd2474600db38504b4dcc2db1f1` |
| test12 | 2027-01-01 | `9b45bff6ab6a08d69718e644fb0d2410208c5b7c8dc2c0ff372af99e4bdc68a5` |
| test13 | 2027-01-01 | `403ba8a343e85bf3949bd951533e26b8201db1ba4457a88d69475834f022f2bb` |
| test14 | 2027-01-01 | `207a50e53cf43ead204e00bf85b706985844576a88001a43e233a4f3d6fed165` |
| test15 | 2027-01-01 | `2313291ac3ce2f713d5dc9f87414b966538c03368922e316e3a209406e44d1d5` |
| test16 | 2027-01-01 | `24bb62629a29d6622f275c449d73d0e8dac9ac1e6ee337e171befaa99fb53a4b` |
| test17 | 2027-01-01 | `3e8025330f2ad49c0302175fd7c5e053545fa39bb319f2461079fcaa01827149` |
| test18 | 2027-01-01 | `d6ae7f153c82f2ae0c0ab6e5bb06dcacb517a3e7396f59b1fc7d555716cd53bd` |
| test19 | 2027-01-01 | `ede75c4f4fcbf95ea99d513fec02dc1f559dd2e704c235b23bc045380385ee0e` |
| test20 | 2027-01-01 | `8a68bae3f0efb07834d760488de7a9941748f5b75ca2a8bb31f1ff0782e286bc` |
| test21 | 2027-01-01 | `4ffd516705208eecdf88390791b1365d30de774eddd96fd130796cd212dcc2c8` |
| test22 | 2027-01-01 | `2c8298ecf57bd2602c687553a826a7ca973170b8fcc37477ee774bd7acd47aa7` |
| oot-v0.9.0 | 2027-01-01 | `1af87077149e736dae2135559eaf70f6cd4770b317e31b08801654df72ac1ef1` |
