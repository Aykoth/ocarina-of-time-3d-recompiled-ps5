# Licences and notices

- The PS5 port (`ps5/`, `scripts/`, `setup/` and the changes in `ps5-changes.patch`) is GPL-3.0-or-later; the text is in `LICENSE`.
- `upstream/` is TriAevum (https://github.com/coccofresco/TriAevum) at the commit in `UPSTREAM_COMMIT`, with those changes. Its notices are `upstream/THIRD_PARTY_NOTICES.md`, `upstream/LICENSE_SCOPE.md` and `upstream/LICENSES/`. They also describe parts that are NOT here: Pascal Gilcher's iMMERSE module and M-1's SingleScreen files.
- `deps/SDL` (zlib) and `deps/nlohmann-src` (MIT) carry their own licence files.
- The app links Mesa's RADV (MIT) and the platform parts of the PS5 kit and ps5-payload-sdk (GPL-3.0); see `PS5-KIT-NOTICE.md`.
- The translated game code in the app is made by TriAevum's tools from the game's program. Its source form is in TriAevum's own release packages (`scripts/extract-release.sh` takes it from there). No claim is made over Nintendo's or Grezzo's work.
- The icon and the pictures show Nintendo's artwork and trademarks. They are not covered by the GPL, and no rights in them are granted.
