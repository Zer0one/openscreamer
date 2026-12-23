# Screamer Rally R5

> **Stato corrente, 2026-11-17:** R3/R4 riaperti per ripristino fedele delle routine originali. Percentuale complessiva **N/D**; le accettazioni sotto riportate sono evidenze storiche limitate ai rispettivi casi. R5 richiede ricertificazione dopo il ripristino. Roadmap e criteri attivi: [revisione della recomp](SCREAMER_RALLY_RECOMP_ROADMAP.md), [registro v2](SCREAMER_RALLY_RECOMP_REVIEW.json).

The ARM64 application is installed at `/Users/andrea/Retro/Apps/OpenScreamer/OpenScreamer.app`. Open it from Finder. The sibling `screamer`, `screamer2` and `screamerrally` symlinks point to content under `/Volumes/MacBook External Drive/Retro/_Media/PC (Microsoft - MS-DOS)/Games (_Custom)/OpenScreamer`. Keep the external drive mounted.

Rally uses its original CONFIG, DATA and GFX folders plus the prepared music folder. All 86 installed content files match their source SHA-256 hashes. The installed application carries its SDL libraries and licence notices. Application discovery and Rally launch were observed through Finder.

The main launcher offers Screamer, Screamer 2, Screamer Rally and Options. Options contains Resolution, Colors, Render, Backend and Back. Confirm or click a row to cycle its value. Keyboard arrows, controller D-pad or left stick select a row. Enter, controller A or Start confirm. Escape, controller B or Back return to the parent page.

The selected resolution is 320×200 or 640×400. Colors selects 256 or 65K. Render selects Software or 3Dfx. Backend selects Metal or OpenGL. The backend is applied when the game starts. These preferences are shared across games in `launcher.cfg` within the existing settings directory. Existing records, game profiles and replays retain their namespaces. Old saved variant IDs migrate to the initial global preferences.

Screamer uses software rendering with 256 colours. Screamer 2 and Rally support both colour depths and 3Dfx. Selecting 3Dfx uses 65K for that launch. The requested global values are retained when a game needs an adaptation.

The value field has eight fixed character positions and right alignment. When a value changes, every occupied position in the old or new value rotates, including characters shared between the alternatives. The old character changes at the midpoint. Adjacent rotations start 45 ms apart. Labels and padding shared by both values remain stationary.

Finder verification covered the launcher and native race entry in the three Rally profiles. The 256-colour race was observed at low resolution on Metal. The 65K software race was observed at high resolution on OpenGL, including manual acceleration. The 3Dfx race was observed at high resolution on Metal. Fullscreen entry and return to the window were observed on both backends using F11.

The four option regression cases dispatch mouse-button events through the real menu handler, verify the saved preference, and count the rotating value cubes. Resolution rotates seven characters, Colors three, Render eight and Backend six. The native mouse automation repeatedly delivered the same SDL pointer coordinate despite different requested click positions, so that physical pointer path remains unverified by this session. Keyboard navigation was observed directly.

SDL enumerated zero connected joysticks/controllers. The shared controller navigation mapping is implemented. A physical controller test remains pending until hardware is connected.

The installed build passed the eight Rally profile/restart runs. The global preference checks also verify Screamer's software/256 fallback and Screamer 2's 3Dfx/65K selection while preserving the requested global preferences. All eleven native/GPU CTests passed.

Private evidence is retained under `build/verification/r5-*`, `build/verification/launcher-options` and `build/verification/r5-global-fallback`. The installed executable SHA-256 is `e19a27b8e1a9f05142796f11a8b195f9663faa50f36ad9fb62f6f6896b460aba`. Its signature passes deep strict verification.

R5 installation, profile/backend selection and fullscreen acceptance are complete. Physical controller acceptance remains conditional on connected hardware. Native mouse automation has the limitation recorded above. The simulation and host boundary prepared for Libretro is preserved.
