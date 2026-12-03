# Design

Catalog Stream is designed for a 1920&#215;1080 canvas viewed from across the room.
The values below live in `src/ui/theme.h`. Every size there is the base value
below × 1.15 (`BASE_SCALE`), which reads better on a TV, times the UI scale
chosen in Settings (80–130%). Video subtitles keep their size at any UI
scale.

## Shell

The four-tab bottom bar is gone. A **left rail** (`src/ui/tab_bar.*`) carries
the brand, Home / Discover / Search / Library / Settings and the signed-in
profile. It is `S(200)` wide, widens to `S(248)` when it has the focus, and
every tab lays its content out between `tabs::content_left()` and
`tabs::content_right()`, above `tabs::content_bottom()`. Reaching left from
the first column of any grid returns the focus to the rail.

Home is a **cinematic panel plus poster rows**: the panel (`S(430)` tall) is
built from the focused card's own metadata — backdrop, rating badge, year,
runtime, genres, a two-line synopsis and watch progress — and folds down to a
slim `S(104)` title band, on an opaque backdrop, as the focus moves into the
rows. Rows hold eight posters at `S(160)`&#215;`S(240)` with a compact caption
(title plus year or `S2 · E5`), and each row remembers its own focus.

"Who's watching?" (`src/ui/profile_screen.*`) is a centred row of
`S(300)`&#215;`S(268)` tiles, up to five per row. Stremio profiles carry no
picture, so the tile shows the initial on a tinted circle chosen
deterministically from the name, the profile's name, a `PIN` badge when it is
locked, and an accent dot on the profile in use.

Details keeps the full-bleed backdrop (no rail) so the artwork carries the
page, with the rating badge, `year · runtime · genres`, a three-line synopsis,
the episode list and the stream list. A stream list with nothing in it shows a
panel naming the situation and the next step instead of an empty column.

## Typography

Font: Inter (`assets/fonts`), with Noto fallbacks for other scripts (Arabic, Hebrew, Indic, Thai, CJK...).

| Role | Base size | Weight |
|---|---|---|
| Page header / title | 48 px | Bold |
| Section / category header | 32 px | Semi-Bold |
| Card title / menu item | 24 px | Medium |
| Description / muted metadata | 20 px | Regular |
| Subtitles | 42 px | Semi-Bold |

## Colours

The colour tokens use [daisyUI](https://daisyui.com)'s semantic theme roles,
so a screen asks for a role ("a surface", "the focus colour") and never a raw
colour. The values are the brand palette.

| Token | Value | Use |
|---|---|---|
| `BASE_100` | `#051923` | Backdrop canvas (Ink Black) |
| `BASE_200` | `#0C2A38` | Cards, list rows, keys, fields, the tab box |
| `BASE_300` | `#163D50` | Elevated parts on `BASE_200`: key caps, avatar |
| `BASE_CONTENT` | `#EEF1F4` | Text (muted: 60% opacity) |
| `PRIMARY` | `#0070D1` | Focus rings, active tab, progress (Sapphire Sky) |
| `SECONDARY` | `#685CEE` | Focus ring on an already-active item (Majorelle Blue) |
| `ACCENT` | `#84DD63` | Badges, "in use" dots, toasts (Radioactive Grass) |
| `WARNING` | `#F2C14E` | Torrents with 5–14 seeders |
| `ERROR` | `#FF8A80` | Errors, the sign-out confirmation, torrents with under 5 seeders |

As in daisyUI, `PRIMARY` is kept for what has the focus or is selected;
headings use `BASE_CONTENT`.

## Shape

| Token | Base value | Use |
|---|---|---|
| `RADIUS_FIELD` | 12 px | Cards, buttons, keys, list rows |
| `RADIUS_BOX` | 24 px | Large panels |
| `RADIUS_SELECTOR` | pill | Tabs, filter chips, badges |

## Components

`src/ui/components.h` has the shared pieces, each modelled on a daisyUI
component:

| Component | daisyUI | Where |
|---|---|---|
| Focus chrome (`begin_focus` / `end_focus`) | btn, card | Every focusable element |
| `chip` | btn, filter | Tabs, the Library's type and sort filters, the details page's add-on filter |
| `badge` | badge | "3 new episodes" on cards, "In library", a torrent's seeders (green 15+, amber 5–14, red under 5) |
| `progress` | progress | Watch progress, the player's timeline |
| `status` | status | The playing track, the current episode |
| `avatar` | avatar | The signed-in account; profile tiles draw a tinted initial |
| `hints`, `kbd` | kbd | Controller hints (× Select, ○ Back, L1 / R1) |
| `Toast` | toast + alert | Short confirmations and errors |
| Left rail (`tab_bar.h`) | drawer-side, menu | The main tabs plus the profile block |
| Add-on filter (`DetailsScreen::draw_filter`) | tabs-box, smaller | All / one add-on above the streams; L1 / R1 or Up from the first stream |
| Card rows (`card.h`) | carousel | Home and Search |
| Hero panel (`home_screen.cpp`) | hero, overlay | Home: the focused title's backdrop, metadata and progress |
| Poster cards (`draw_poster`) | card | The Library grid: artwork, caption below |

## Focus

- Focused cards, buttons and list items animate in about 150 ms. They scale
  to 1.1× (lists 1.03×) and become fully opaque, with a 4 px ring.
- Unfocused items return to 1.0× and dim to 60% opacity.
