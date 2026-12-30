# Publishing a version

The order in which a version of TETRA Sniffer goes out. Nothing is skipped, and whatever could not be checked is written down with the reason.

1. **Read everything that goes out.** Code, security, links. No token, password or key in the repository. One version number everywhere: `application.fam`,
   `core/vp_config.h`, the README files, `CHANGELOG.yaml`, the site.
2. **Build and freeze.** The same file from two builds, `tests/freeze_sources.py`, then `tests/run_release_checks.py`. Every step has to end with `EXIT 0`.
   Do not run two copies of the simulator at once: some scenarios share a card.
3. **Pages.** `npx impeccable detect` on the served site, at 1280x800 and 390x844, and on the README files rendered to HTML: no findings left. A finding that
   is wrong is explained in the commit, not passed over. Then `tools/site/verifica_site.py`, `test_ux.py` and `test_browser.py`.
4. **Pictures and manuals.** `tools/manual/manual.py --screens` and `tools/site/frame_screens.py`, printed from the final build.
5. **Texts.** Read aloud once. Plain words, English first, a short paragraph in Romanian where people need it. No badges, no counters, no emoji in headings.
6. **One commit**, pushed to `main`.
7. **The release.** Actions, *Publish the release*. It takes the file the site serves, checks its sum and attaches both.
8. **Look at it live.** The release is the latest one, the file people download has the sum in `docs/download/`, the site shows the version.
