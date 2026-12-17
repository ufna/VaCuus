---
title: Privacy
description: How this site uses Google Analytics and Yandex Metrica, what they measure and how to opt out.
prev: false
next: false
---

<!-- Keep this notice in sync with public/vacuus-analytics.js and .vitepress/config.mjs. -->

# Privacy

**This site uses Google Analytics 4 and Yandex Metrica** to see which pages people visit
and how they find their way through the documentation.

## What the services measure

- Pages you open, including visits to another page without a full reload.
- Which site referred you and which outbound links you follow.
- Browser, device type, screen size, language and approximate location.
- Where you click on a page. Yandex Metrica uses this information to build a click map.
- Which support options, download links, payment methods and demo links you choose.
- When you start a message, submit it and return from a successful submission. Our events contain no message text or email address. A timestamp in session storage expires for counting after five minutes and prevents counting a refreshed confirmation twice.

Both services can set cookies to distinguish visits and returning browsers. Google Analytics
uses [`_ga` cookies](https://support.google.com/analytics/answer/11397207) and Metrica uses
`_ym_*` cookies.

**Session Replay is off.** The [site's analytics code](https://github.com/ufna/VaCuus/blob/master/site/public/vacuus-analytics.js)
disables Yandex Webvisor, Google signals and ad personalization.

## Northbound Expedition

[The playable demo](https://vacuus.ufna.dev/play/) uses a service worker to cache
game files in your browser. The game stores settings and saved expeditions on
this device. Clearing site data removes those files and your progress.
The demo reports when the menu becomes playable or startup fails. We disable
the click map in the demo and send no game inputs, saved progress or error details.

## Author contact and consultation certificates

The [contact form](/support#contact) sends your reply address, topic and message to Vladimir Alyamkin through the VaCuus payment service and Resend. He uses these details to answer questions and discuss your project. The form creates no order. Please leave out credentials and confidential material. Telegram and your email provider process messages you send through their services.

For direct consultation purchases we keep the certificate name, email, amount, order reference, terms version and payment status to verify payment and arrange the session. Heleket processes international payments. The payment service counts checkout requests, confirmed payments and certificate delivery separately. No third-party analytics script or tracking pixel runs on the checkout form, order status or certificate pages. Resend delivers the certificate by email. Anyone with your private certificate link can read the certificate, so keep the link private. The payment service uses a salted hash of your IP address to limit automated submissions.

[ОПТКОД](https://optcode.team/privacy-policy.html) processes Russian invoice requests separately. Contact <ufna@ufna.dev> to ask about your data.

The [previous terms of sale](/legacy-terms) describe personal data used for existing orders and certificates.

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
