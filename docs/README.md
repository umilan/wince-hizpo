# Knowledge base

| Doc | Read it when |
|---|---|
| [device.md](device.md) | anything device-related: identity, firmware versions, launch rules, filesystem, passwords, safe vs risky, open questions |
| [sd-card-guide.md](sd-card-guide.md) | putting CE Probe on the SD card and running it in the car (source of `release/CEProbe-instructions.pdf`) |
| [preview.md](preview.md) | running CE Probe in a browser (simulated unit) and how that build works |
| [ceprobe.md](ceprobe.md) | what each CE Probe page does and where its output goes |
| [reverse-engineering.md](reverse-engineering.md) | the plan for changing the car UI (images, button positions) |
| [toolchain.md](toolchain.md) | how CE ARM `.exe` files are built without the CE SDK |
| [apps.md](apps.md) | separate apps that Home starts from `\SDMMC\Apps\` (folder layout, app.txt, the Home button, theme.txt) |
| [app-project-brief.md](app-project-brief.md) | the brief to paste into a new project that builds such an app |
| [nav.md](nav.md) | our own Navigation app: OSM map with the route to Trnavská 47 precomputed, GPS, turn by turn |
| [navit.md](navit.md) | Navit (navigation) on the card: which build, the Slovakia map, our navit.xml changes |
| [roadmap.md](roadmap.md) | the owner's feature wish list, feasibility per item, suggested order |
| [plan.md](plan.md) | the next steps, quick wins first |

Device dumps brought back from the car go in `device-dumps/<date>/` (git-ignored: they can
contain personal data). What a dump teaches us goes into `device.md`.
