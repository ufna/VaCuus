---
title: Privacy
description: How this site uses Google Analytics and Yandex Metrica, what they measure and how to opt out.
prev: false
next: false
---

<!-- Keep this notice in sync with .vitepress/config.mjs and theme/index.js. -->

# Privacy

**This site uses Google Analytics 4 and Yandex Metrica** to see which pages people visit
and how they find their way through the documentation.

## What the services measure

- Pages you open, including visits to another page without a full reload.
- Which site referred you and which outbound links you follow.
- Browser, device type, screen size, language and approximate location.
- Where you click on a page. Yandex Metrica uses this information to build a click map.

Both services can set cookies to distinguish visits and returning browsers. Google Analytics
uses [`_ga` cookies](https://support.google.com/analytics/answer/11397207) and Metrica uses
`_ym_*` cookies.

**Session Replay is off.** The [site's analytics code](https://github.com/ufna/VaCuus/blob/master/site/.vitepress/config.mjs)
disables Yandex Webvisor, Google signals and ad personalization.

## Northbound Expedition

[The playable demo](https://vacuus.ufna.dev/play/) uses a service worker to cache
game files in your browser. The game stores settings and saved expeditions on
this device. Clearing site data removes those files and your progress.

## Purchases

Buying a commercial licence happens on a separate checkout. The [terms of sale](/terms)
explain how the checkout uses your email address and the name on your certificate.

## Who sees the statistics

The site's author, Vladimir Alyamkin, can view reports in Google Analytics and Yandex Metrica.
You can read [how Google processes data from partner sites](https://policies.google.com/technologies/partner-sites),
the [Yandex privacy policy](https://yandex.com/legal/confidential/) and the
[Metrica terms of use](https://yandex.com/legal/metrica_termsofuse/).

## How to opt out

- With JavaScript enabled, this site skips both analytics scripts when your browser sends
  Do Not Track or Global Privacy Control.
- Google and Yandex offer browser extensions to opt out of
  [Google Analytics](https://tools.google.com/dlpage/gaoptout) and
  [Yandex Metrica](https://yandex.com/support/metrica/en/general/opt-out).
- You can also block requests to `www.googletagmanager.com` and `mc.yandex.ru`.
  Blocking the latter also stops Metrica's tracking pixel when JavaScript is disabled.

For questions about this page, email <a href="mailto:ufna@ufna.dev">ufna@ufna.dev</a>.
