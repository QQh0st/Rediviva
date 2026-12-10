# [Archived] AGENTS.md: document the host build smoke test

- Originally opened: 2026-10-08 14:33 UTC
- Original base branch: `next`
- Original head branch: `cursor/cloud-agent-build-notes-c3df`
- Outcome: merged into next 2026-10-12 21:57 UTC

Originally merged into the `next` branch, which was abandoned. The commits were not kept in the cleaned history.

## Original description

<!-- CURSOR_AGENT_PR_BODY_BEGIN -->
## Summary

* Document the Cloud Agent host toolchain (gcc-12, `scripts/checkdeps`) and the `make:host` smoke command.

## Testing

* Installed the host packages from `Dockerfile` / `scripts/checkdeps` on Ubuntu 24.04 and ran the install script twice.
* `PROJECT=ROCKNIX DEVICE=AMD64 ARCH=x86_64 ./scripts/build make:host` produced `build.ROCKNIX-AMD64.x86_64/toolchain/bin/make` (GNU Make 4.4.1).
* `scripts/checkdeps` exited 0. AMD64 `show_config` reported `x86_64` / `x86-64-v3`.

## Additional Context

* Device image targets are unchanged. This does not add a `.cursor/environment.json`.

---

### AI Usage

**Did you use AI tools to help write this code?** YES
<!-- CURSOR_AGENT_PR_BODY_END -->

<div><a href="https://cursor.com/agents/bc-c93ae4c5-9bcd-4084-94d8-867b7aebc3df?cursor_ref=pr_footer&cursor_cta=open_in_web"><picture><source media="(prefers-color-scheme: dark)" srcset="https://cursor.com/assets/images/open-in-web-dark.png"><source media="(prefers-color-scheme: light)" srcset="https://cursor.com/assets/images/open-in-web-light.png"><img alt="Open in Web" width="114" height="28" src="https://cursor.com/assets/images/open-in-web-dark.png"></picture></a>&nbsp;<a href="https://cursor.com/background-agent?bcId=bc-c93ae4c5-9bcd-4084-94d8-867b7aebc3df&cursor_ref=pr_footer&cursor_cta=open_in_cursor"><picture><source media="(prefers-color-scheme: dark)" srcset="https://cursor.com/assets/images/open-in-cursor-dark.png"><source media="(prefers-color-scheme: light)" srcset="https://cursor.com/assets/images/open-in-cursor-light.png"><img alt="Open in Cursor" width="131" height="28" src="https://cursor.com/assets/images/open-in-cursor-dark.png"></picture></a>&nbsp;</div>
