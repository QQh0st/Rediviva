# [Archived] Remove EmulationStation and start onion-launcher

- Originally opened: 2026-10-28 02:33 UTC
- Original base branch: `cursor/onion-grid-scroll-3bb1`
- Original head branch: `cursor/remove-emulationstation-3bb1`
- Outcome: closed 2026-10-28 02:59 UTC

Closed without merging. The original commits were not kept in the cleaned history.

## Original description

<!-- CURSOR_AGENT_PR_BODY_BEGIN -->
## Summary

* Remove the EmulationStation package and stop building it into the image.
* Sway devices start `onion-launcher.service`. Weston kiosk devices (RK3588 libmali) launch `/usr/bin/start_onion.sh`.
* Keep `es_input.cfg` and `es_systems.cfg` on their existing paths. The catalog generator is unchanged.
* The launcher window class stays `emulationstation`, so the existing sway focus rules still match.

## Testing

* `bash -n` / `sh -n` on the edited scripts.
* `es_input.cfg` parses as an `inputList` with 81 controller entries.
* `010-uimode` cases: desktop ini, empty startup, a stored `/usr/bin/start_es.sh` value, a missing launcher binary, and a custom startup path.
* No device image was built. `.img.gz` / `.tar` artifacts are not attached.

## Additional Context

* `es-themes` remains in the tree and is no longer part of `PKG_UI`.
* `vertical-check` still looks for `/usr/config/emulationstation/resources/arcaderoms.xml`. That file came from the EmulationStation resources and is no longer installed, so vertical arcade detection fails closed.
* Upgraded installs that stored `weston.startup=/usr/bin/start_es.sh` are rewritten to `/usr/bin/start_onion.sh` on the next boot.

---

### AI Usage

**Did you use AI tools to help write this code?** YES

<!-- CURSOR_AGENT_PR_BODY_END -->

<div><a href="https://cursor.com/agents/bc-265ea617-b573-4439-b1de-4499feb73bb1?cursor_ref=pr_footer&cursor_cta=open_in_web"><picture><source media="(prefers-color-scheme: dark)" srcset="https://cursor.com/assets/images/open-in-web-dark.png"><source media="(prefers-color-scheme: light)" srcset="https://cursor.com/assets/images/open-in-web-light.png"><img alt="Open in Web" width="114" height="28" src="https://cursor.com/assets/images/open-in-web-dark.png"></picture></a>&nbsp;<a href="https://cursor.com/background-agent?bcId=bc-265ea617-b573-4439-b1de-4499feb73bb1&cursor_ref=pr_footer&cursor_cta=open_in_cursor"><picture><source media="(prefers-color-scheme: dark)" srcset="https://cursor.com/assets/images/open-in-cursor-dark.png"><source media="(prefers-color-scheme: light)" srcset="https://cursor.com/assets/images/open-in-cursor-light.png"><img alt="Open in Cursor" width="131" height="28" src="https://cursor.com/assets/images/open-in-cursor-dark.png"></picture></a>&nbsp;</div>
