---
applyTo: "**/dashboards/kobo*.yaml,**/dashboards/kobo*.yml,**/dashboards/kobo*.json,**/www/kobo/**,**/customizations/kobo/**,**/kobo*/tabs.json,examples/home-assistant/**"
---

# Kobo dashboard style guide

## Scope and navigation

- Inspect the existing Home Assistant dashboards, entity IDs, supported controls and permissions first. Reuse actual IDs. Mark missing mappings as placeholders and ask before adding devices.
- Keep the reader dashboard separate. Leave the default dashboard, desktop layout, other users and access rules unchanged. Never store secrets or session data in a card, image or tab file.
- Use one full-width card per Panel view. A stack counts as one card. Give each ordinary view a stable path and match it to a same-server tab in the reader. Omit `section` unless the dashboard implements the companion adapter.
- Let the reader own its tabs and status controls. Avoid duplicate navigation. Scope any full-screen behavior to the dedicated reader view. Preserve normal browser navigation and an exit route.

## Portrait layout

- Test the content at **536 × 679 CSS pixels**. At 2× scale this fills the Clara Colour below its 90-pixel native header. Do not reserve that space a second time.
- Use a white canvas, near-black lines and text, square controls and short mixed-case labels. Start at 16 px for body text and 20 px for section titles. Keep tap targets at least 44 × 44 CSS pixels.
- Show state with text, shape or fill as well as color. Keep room fills white. Use circles for bulbs and squares for other devices. Avoid shadows and animated transitions.
- On a custom floor plan, keep the map still and reserve the bottom 172 CSS pixels for controls. Tapping a marker selects it. Only an explicit control changes a device. Never scroll on selection.
- Show only supported controls. Start color-capable lamps on Color. Show the White/Color switch only when both modes exist. Preserve manual choices during state updates. Keep brightness in the same position.
- Group scenes by room or activity. Use two compact columns, keep each heading with its controls and paginate when needed. Show a clear selected state.

## E-ink and verification

- Update only the affected marker, value or scene. Keep sliders mounted during a drag. Preview locally, then send the final value after a short pause (200 ms for lights, 250 ms for temperature).
- Follow server permissions. Preserve read-only views. Show unavailable or stale data clearly and keep controls disabled until the connection is verified. Confirm sensitive actions.
- Use simulated states and a recording service stub. Test a white lamp, a color lamp, a long room name, a read-only account, a disconnect and wake on the second tab. Check for clipping, layout jumps and duplicate commands. Never exercise live hardware during UI tests.
- Report changed files, view paths, entity substitutions and what still needs a reader test. Ask before deploying to Home Assistant.
