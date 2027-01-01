# What was fixed or added in this port

"In TriAevum too" means the fault is in the shared code, not only on the PS5. "Confirmed" means seen working on a PS5.

| What players saw | Cause | Fix | State |
|---|---|---|---|
| A wait of up to 13 minutes at the intro | Grass files were read one byte at a time | Read in large blocks. The grass itself was removed later | Confirmed |
| Save times four hours off | The PS5 gives no time zone to the program | Time is converted another way | Built in; the date is still one day ahead, in TriAevum too |
| Every menu page change showed a wrong picture for about 0.1 s | The page margins changed before the page was drawn | The last complete picture stays until the new page is ready (`triaevum_menu_page_hold.h`) | Confirmed |
| After Start on the file screen, a dark strip and a black box. In TriAevum too | The fade was drawn in a smaller area and in the wrong order | The whole picture fades together (`triaevum_frontend_fades.h`) | Confirmed |
| No Link on the file screen with a finished save, when the optional Link model is installed. In TriAevum too | That pack replaces the file-screen model with an almost empty one | The original model is used there | Confirmed |
| Item pictures for R2, Square and Triangle did not move with their button. In TriAevum too | Two lists in a different order | Order corrected | Not yet confirmed |
| Save page buttons were cut off at the edge while sliding in | The page was not widened to the full picture | Widened | Not yet confirmed |
| The Create hint showed on empty item squares | It did not check the square | It does now | Not yet confirmed |
| The minimap ignored the HUD size | It was drawn by the original code only | It follows the HUD size | Built in |
| A flash when diving, and streaks when the camera crosses the water | In-between pictures could mix two different effects (suspected). TriAevum's water layer was drawn right at the camera | Only matching objects are blended; the layer fades near the surface | Confirmed |
| Pauses when stepping through the song list | Each song name was drawn twice, very large, every time | Names are kept, and uploads no longer wait for the graphics chip | Built in |
| Quit left the app hanging | The PS5 refuses a normal process exit | The system closes the app | Confirmed |
| The program could stop on a texture border mode. In TriAevum too (their PR #168) | No stored border colour | The colour is passed on to the texture sampler | Built in; seen and confirmed in Majora |

**Added:** right-stick camera by default, return to the title screen, six optional cheats (rupees, hearts, magic, items, moon jump, speed), controller navigation in the graphics window, and problem reports.

## Checked, and not a fault
- The Lens of Truth cannot be used in the Temple of Time: the original game forbids it there. It works in the graveyard and the Shadow Temple entrance.
- Without a finished save, the file screen shows only the sky, as on a 3DS.

## Still open
- Short pauses the first time some effects appear, and when a new area loads
- The European version has not been tried on a PS5
- The game has not been played from start to end
