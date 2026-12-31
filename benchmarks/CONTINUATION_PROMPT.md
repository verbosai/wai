# WAI Session Continuation Prompt (`NC-Deck v2.5`: Live Review Follow-up)

**Project:** `IngeniiImperator/wai` (`<REPO_ROOT>` = `/home/syntaxis/Tools/Wai/wai`)
**Author:** `Syntaxis`
**Active Branch:** `feat/wii-cyberdeck-v2.5` (tracks `fork/feat/wii-cyberdeck-v2.5`, HEAD `8f07c5a`, based on `origin/main` @ `dc85991`)
**Target:** Resume after the live Homebrew Channel review of `NC-Deck v2.5` on retail Nintendo Wii (`4.3U`). Capture operator findings, keep catalog UI and storage policy as design work until Syntaxis asks to implement, and do not invent new hardware results.

---

## Copy-Paste Continuation Prompt

```text
Continue work on IngeniiImperator/wai on branch feat/wii-cyberdeck-v2.5 as Author Syntaxis.
Read benchmarks/AGENTS.md, benchmarks/PROVENANCE.md, benchmarks/scratchpad.md, benchmarks/CONTINUATION_PROMPT.md, and benchmarks/content/notes/site-version-control/svc-024-wii-cyberdeck-v2-5-cactus-trio-and-dory-bridge.md first.

### 1. Identity, Governance & Strict House Rules
- Project & Author: IngeniiImperator/wai, Author = Syntaxis (git config user.useConfigOnly = true, user.name = Syntaxis).
- Repo layout: the working git repo is /home/syntaxis/Tools/Wai/wai. The outer /home/syntaxis/Tools/Wai checkout currently has no commits on main and only untracked trees; do not treat it as the project history. Keep work inside the standalone wai monorepo (wiillama/, iiama2/, ftpii-sd/, cactus/, wii-eth/, wii-mesh-worker/, benchmarks/).
- Scope Boundary: k3s-orchestrator/ and mani-mal/routeForge are intentionally in .gitignore and excluded pending review by Syntaxis. Bud-Decision-Studio (license: null) is NEVER vendored (optional localhost HTTP sidecar only). Keep external reference repositories untouched. Nothing from this project goes into Verbos (norma-agent stays untouched). Norma foundation notes may be read for UX laws.
- RULE 9 (Zero Dashes): NEVER emit Unicode em dashes (\u2014) or en dashes (\u2013) anywhere in code, comments, plans, docs, or chat responses. Use ASCII hyphens (-), colons, or parentheses.
- RULE 7 (Redaction & Attribution): Always redact the Wii LAN IP as <WII_LAN_IP>, MAC as 00:1b:ea:xx:xx:xx, and local username as <BUILD_USER> in all committed files, logs, and responses. Author = Syntaxis explicitly. HBC coder is Syntaxis. Upstream WiiLlama credit for ved1j stays in benchmarks/PROVENANCE.md and wiillama/LICENSE.
- Safety & Permissions: Explain every command in visible prose before running it, and wait for explicit Syntaxis confirmation before running any sudo command. On Linux 7.0.0-56-generic, pass required_permissions: ["all"] on Shell calls and use /usr/bin/git for HTTPS remote operations. Always wrap ftpii-sd FTP sessions in try ... finally: client.site_exit() so HBC reopens 4299/tcp cleanly.
- Do not commit unless Syntaxis asks. Do not deploy, wiiload, or FTP-push unless Syntaxis asks. Do not implement catalog UI or RAID unless Syntaxis asks.
- Norma notes: quoted order, created, and updated strings; slug matching the filename stem; version "v0.1.0"; C2-squared echelon order (Objective -> Function -> Process -> Task -> Structure -> Physical); full-line <!-- echelon: ... --> tags on ADRs and ERs; zero em dashes or en dashes; no real emails, secrets, or unredacted personal LAN identifiers. UI work names the applicable Norma ux-* laws (UX-000 through UX-019) or says why none apply.

### 2. Working Tree & Dist Metadata (verified 2026-12-31)
- Branch feat/wii-cyberdeck-v2.5, HEAD 8f07c5a1717885bdd30c64b5d9e35d57a3ddbc9d ("docs(changelog): record PR #2 in NC-Deck v2.5 entry").
- Dirty files only: benchmarks/PROVENANCE.md and wiillama/dist/sd/apps/wiillama/meta.xml. Leave them uncommitted unless asked.
- wiillama/dist/sd/apps/wiillama/meta.xml currently has <coder>Syntaxis</coder>, <version>2.5</version>, size 744 B, SHA-256 d21b4f734b592ed5c24bc7832acc8dde388fd57bcc2de6fd07c7a6049842c076. Description was refreshed for NC-Deck v2.5. Dist boot.dol remains 2,544,864 B, SHA-256 1dbeb417d429eeff30c5f6ff45d425a4f7e57587168edaf6c443845c87d88bf4.
- This continuation-prompt pass did not contact the console. SD sync of the Syntaxis coder meta.xml is still pending unless a later session verifies SD:/apps/wiillama/meta.xml by SITE SHA256. HBC reads SD:/apps/wiillama/meta.xml, so the live channel will keep the previous coder string until that file is copied.
- scratchpad.md and PROVENANCE.md Section 4 "Last Verified Live SD Card State" still list the last SITE SHA256 table as v2.4 (boot.dol 8959bbfe..., meta.xml 121a9a15...). The live HBC review already showed version 2.5. Do not rewrite that SITE SHA256 table until a real SD readback is done. Do not invent v2.5 SD hashes.

### 3. Live Homebrew Channel Review of NC-Deck v2.5 (operator observations only)
These are console observations from Syntaxis. They are not new bench numbers.
- HBC showed version 2.5. At review time the coder string was still the previous dual credit. Dist meta.xml was later set to Syntaxis only.
- Load felt fast. Needle loaded. model.bin loaded.
- Sketch was not tested (no ready test path in that session).
- Calculator works. It is hard to use without a keyboard.
- Notes save. Syntaxis did not know how to open them again. Access today is SD:/wai/notes (files like note-1.md). On console: Tools > Notes > list, then read NAME. Chat also accepts "show my notes" or "read note-1". There is no note-browse screen yet.
- Countdown timer is a local Cyberdeck tool (timer_alarm), same family as notes and math. It is not Cactus model setup. Start it from Tools > Timer. Needle may call it.
- Status exists. Syntaxis asked for more insight (SD layout, notes, mic, config path, bridge IP). Current status reports MEM1/MEM2 free, FPS, network, bridge RTT, Needle ready. CPU temp stays n/a.
- Vision was empty: no images in SD:/wai/images. Decoder accepts PNG and BMP only. JPEG is wanted. Need a way to get files onto the console besides pulling the SD card. ftpii-sd already exists. A tiny Wii web upload page was discussed and was not built.
- Voice said the bridge is off. Bridge stays off until SD:/wai/config.ini has [bridge] ip (port default 4310). Voice needs a LAN cactus-bridge. Capture path: USB UAC1 microphone, or a WAV in SD:/wai/audio. Whistle runs on the LAN bridge, not on the Wii. USB UAC1 on real hardware is still untested.

### 4. Model Residency, RAM, and Storage Policy
- At boot, one LLM is resident in MEM2 (normally model.bin / Minueza-32M-Chat when present). Needle v1 is resident in MEM1 by default. Generation waits for a prompt, except chat warm-up or WKV1 KV restore after a chat model loads. Other discovered .bin files stay on SD until swapped. Whistle, Mirage, and Needle 3 never load on the Wii.
- Catalog on SD (USB fallback root when SD is missing). RAM holds the open item only: one note, one preview, one WAV header. Do not build a RAM library.
- Telegram TinyASR does not fit Wii RAM. Runtime working set is on the order of 100-170 MiB. A retail Wii has about 75 MiB usable RAM. Keep ASR on the LAN bridge.
- Extra SD offload does not create the 402 KiB MEM2 spare while Minueza-32M and Needle stay co-resident. If more MEM2 is required later, the backdrop cache (1,228,800 B) is the first MEM2 lever. That is a buffer-policy change, not a catalog move.
- RAID: do not RAID 0 or RAID 1 across SD+USB. Keep the live catalog on SD, put overflow and extra .bin files on USB, and if mirroring is ever added, mirror notes plus config.ini only. GameCube memory cards are not a catalog disk (tiny, not FAT, no CARD API in wiillama). Do not implement RAID unless asked.
- SD and USB NAND archive (`ER-041`, verified on SD): BackupMii writes SD-root nand.bin and keys.bin and replaces those two files on a later dump. NC-Deck home screen NAND VAULT (and Tools -> NAND vault), host helper benchmarks/nand_archive.py, and fallback nand-archive.dol copy the current pair into SD:/wai/nand-archive/ and/or USB:/wai/nand-archive/ (golden/ on the first archive, dated folders after that) without rewriting BootMii firmware or console NAND. Physical front FAT32 SD passed 9/9 on-console checks on Wii 4.3U (`<WII_LAN_IP>`); the tested 8 GB USB flash drive mounted on usb: (`7.44 GiB` FAT32) and failed closed with stock IOS58 errno=5 (`I/O error`) on multi-sector writes. Do not deploy unless asked.

### 5. Catalog UI (mockups only; no Wii C catalog UI in tree)
No Wii C catalog screen exists yet (ui.c screens are SCR_LOADING, SCR_HOME, SCR_STORY, SCR_INPUT, SCR_CHAT, SCR_TOOLS, SCR_SKETCH, SCR_VISION, and SCR_NAND).
Operator taste from the review:
- Liked Ops Console V2 (SD tree + open record + telemetry).
- Disliked Archive cabinet and Channel atlas.
- Wanted a 90s boxy NeXT look, more ways to interact, and Browse vs Inspect tempos.
- Later asked for 2 more GUIs under Norma UX laws: Answer Desk and Card Plan.
Illustrative mockups (not on-console UI), under /home/syntaxis/.local/state/cursor/agent-stores/cursor_agent_stores/e5341005-5be0-4e3e-811f-52226240a689/files/:
- visualizations/catalog-ui-options.html (Archive cabinet, Channel atlas, first Ops Console)
- visualizations/ops-console-v2.html (Ops Console V2 plus Ledger strip and Record dock)
- visualizations/ops-console-v2-next.html (NeXT skin of Ops Console V2, File Viewer, Shelf Reader, Browse vs Inspect)
- visualizations/norma-catalog-guis.html (Answer Desk and Card Plan)
Sample catalog entries in those pages are illustrative. Do not treat them as SD contents.

### 6. Next Steps (ask Syntaxis before acting)
1. Confirm whether to FTP the updated dist meta.xml to SD:/apps/wiillama/meta.xml and record SITE SHA256. Do this only if asked.
2. If asked, walk Notes, Status, bridge setup, and Vision on the live console. Sketch and USB UAC1 remain untested on hardware.
3. If asked to continue catalog work, start from Ops Console V2 / NeXT Browse-Inspect, or from Answer Desk / Card Plan, then implement Wii C only after a layout is chosen.
4. JPEG decode, keyboardless calculator, note browser, richer status, and a tiny Wii upload page are live-review requests. None of those were implemented in the review session.
5. Update scratchpad.md and the PROVENANCE SD table only after real verification. Condense the completed stage per AGENTS.md. Keep raw telemetry in gitignored .audit/.
6. ER-041 is accepted and the helpers are in tree. Remaining work is physical FAT32 SD-card verification. Do not wiiload or FTP nand-archive.dol unless asked.
```

---

## Quick Reference: Verified Key Paths & Endpoints
- **Wii LAN Target:** `<WII_LAN_IP>` (`00:1b:ea:xx:xx:xx`), ports `4299/tcp` (`wiiload`), `2121/tcp` (`ftpii-sd`), `4310/tcp` (`WMSH`)
- **Primary Wii App (`NC-Deck v2.5`):** `wiillama/wii/source/` (`main.c`, `ui.c`, `deck_app.c`, `deck_tools.c`, `deck_media.c`, `bridge_client.c`, `needle_rt.c`, `audio_mic.c`, `llm.c`)
- **HBC Dist:** `wiillama/dist/sd/apps/wiillama/{boot.dol,meta.xml,icon.png}` (`meta.xml` coder `Syntaxis`, SD sync pending)
- **Deck Data:** `SD:/wai/notes`, `SD:/wai/images`, `SD:/wai/audio`, `SD:/wai/config.ini`, `SD:/wai/models/needle_v1_q4.wnl`
- **Cactus Bridge & Dory:** `cactus/bridge/` (`cactus_bridge.py`, `Dockerfile.dory`, `probe_whistle_cact.py`, `README.md`)
- **Native Wii Needle:** `cactus/wii-needle/source/` (`needle.c`, `needle.h`, `matmul_ps.S`, `export_needle_wii.py`)
- **Mesh Protocol & Worker:** `wii-mesh-worker/include/mesh_proto.h`, `wii-mesh-worker/source/` (`mesh_worker.c`, `mesh_net.c`)
- **Norma Architecture & Runbooks:** `benchmarks/content/notes/site-version-control/svc-024-wii-cyberdeck-v2-5-cactus-trio-and-dory-bridge.md`, `benchmarks/content/notes/operations-runbooks/rb-003-cactus-suite-and-multi-wii-mesh.md`
- **Catalog Mockups:** `/home/syntaxis/.local/state/cursor/agent-stores/cursor_agent_stores/e5341005-5be0-4e3e-811f-52226240a689/files/visualizations/`
