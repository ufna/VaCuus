# Publishing vacuus.ufna.dev

The site runs on hgdev-www alongside niv.team. The product pages, buyer docs,
videos and [Expedition](../Expedition/Web.md) share one origin. The checkout
service at pay.vacuus.ufna.dev has its own DNS, certificate and deployment.

## Build a local copy

Use Node 22, npm and Python 3. A site-only checkout can set
`GIT_LFS_SKIP_SMUDGE=1` before cloning. The plugin itself still uses LFS.

```sh
cd site
npm ci
npm run build
npm run preview
```

The first build downloads about 240 MB from `https://vacuus.ufna.dev/media/`.
Each public file has a content-addressed URL and a SHA-256 pin in
`site/media.sha256`. Subsequent builds reuse matching local files. Move aside a
mismatched file to fetch the pinned version. `npm run dev` skips the game.

## Update a video or the game

Keep optimized posters and README art in Git. Never commit site videos or game
archives, including through LFS. Keep the original media backed up separately.
Only upload files approved for public download. The Shipping ZIP excludes debug
files and the build unpacks it into `/play/`.

1. Replace the ignored file locally. For the game, follow the [packaging guide](../Expedition/Web.md).
2. Record changed files with paths relative to `site/` and verify the site.

   ```sh
   python3 site/scripts/media.py --pin public/northbound/aurora-vault.mp4
   (cd site && npm run build)
   ```

3. Run `Tools/Site/upload.sh hgdev-www` with the operator's SSH alias and pinned
   host key. It sends missing objects to the web account and verifies remote
   checksums. Existing objects are never overwritten. Preserve earlier versions
   for rollbacks and older checkouts.
4. Commit the manifest and any source changes, then push to `master`. Keep the
   public video links under `/northbound/` stable for readers.

## Automatic publication

The systemd timer checks public `master` about every five minutes. It rebuilds
after changes to `site/`, `docs/buyer/`, the Northbound gameplay module or the
benchmark measurements. The publisher uses a dedicated sparse clone and reads
the media store locally. It needs no GitHub credentials, Actions or Pages.

The host installs the publisher separately from the branch. Review and reinstall
changes under `Tools/Site/` explicitly. Site builds run as `vacuus-site` with
write access limited to its state, releases and live link. A failed build leaves
the live site untouched. A failed HTTPS check after activation restores the
previous link. Keep recent releases for rollbacks. Unchanged payloads share
disk space through hard links.

```sh
sudo systemctl start vacuus-site.service
sudo journalctl -u vacuus-site.service -n 40 --no-pager
readlink /var/www/vacuus.ufna.dev/live/current
curl -fsSI https://vacuus.ufna.dev/play/
curl -fsSI https://vacuus.ufna.dev/northbound/aurora-vault.mp4
```

## Restore on hgdev-www

Use the host's nginx, Git, rsync, curl, Python 3, Node 22, Corepack and systemd.
The host manages Porkbun DNS-01 and the renewal timer. Issue a certificate
for just `vacuus.ufna.dev` before enabling the vhost. Restore the public media
store from a backup or use the verified upload step above. The release tree is
rebuildable. The media store needs its own backup.

```sh
root=/var/www/vacuus.ufna.dev
id vacuus-site || sudo useradd --system --user-group --home-dir /var/lib/vacuus-site --no-create-home --shell /usr/sbin/nologin vacuus-site
sudo install -d -m 755 "$root"
sudo install -d -o vacuus-site -g vacuus-site -m 755 "$root/live" "$root/releases"
sudo install -d -o web -g web -m 755 "$root/media"
sudo install -m 755 Tools/Site/publish.sh /usr/local/libexec/vacuus-site
sudo install -m 644 Tools/Site/vacuus-site.{service,timer} /etc/systemd/system/
sudo systemctl daemon-reload
sudo install -m 644 Tools/Site/nginx.conf /etc/nginx/sites-available/static-vacuus.ufna.dev
sudo ln -sfn ../sites-available/static-vacuus.ufna.dev /etc/nginx/sites-enabled/static-vacuus.ufna.dev
sudo nginx -t && sudo systemctl reload nginx
sudo systemctl start vacuus-site.service && sudo systemctl enable --now vacuus-site.timer
```

Before a DNS change, test both host addresses using `curl --resolve`. Check
extensionless documentation URLs, a real 404, MP4 byte ranges, both isolation
headers on `/play/`, and cold and warm WebGPU launches. Change only the A and
AAAA records for the exact site name.

## Roll back a release

Stop the timer and wait for any active publish to finish. Select a known good
release from `releases/` and atomically replace the link on the same filesystem.

```sh
sudo systemctl stop vacuus-site.timer
cd /var/www/vacuus.ufna.dev
ls -lt releases/
test -s "releases/$GOOD_REVISION/index.html" &&
  sudo -u vacuus-site ln -sfn "../releases/$GOOD_REVISION" live/next &&
  sudo -u vacuus-site mv -Tf live/next live/current
```

Revert or fix the change on `master`, verify the service, then restart the timer.
