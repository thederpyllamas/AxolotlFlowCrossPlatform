const CACHE_PREFIX = "axolotl-flow-pwa-";
const CACHE_NAME = CACHE_PREFIX + "v1";
const APP_SHELL_URL = new URL("./index.html", self.registration.scope).href;
const PRECACHE_URLS = [
  APP_SHELL_URL,
  new URL("./manifest.webmanifest", self.registration.scope).href,
  new URL("./icons/axolotl-flow-192.png", self.registration.scope).href,
  new URL("./icons/apple-touch-icon.png", self.registration.scope).href,
];

self.addEventListener("install", (event) => {
  event.waitUntil(
    caches
      .open(CACHE_NAME)
      .then((cache) => cache.addAll(PRECACHE_URLS))
      .then(() => self.skipWaiting()),
  );
});

self.addEventListener("activate", (event) => {
  event.waitUntil(
    caches
      .keys()
      .then((keys) =>
        Promise.all(
          keys
            .filter((key) => key.startsWith(CACHE_PREFIX) && key !== CACHE_NAME)
            .map((key) => caches.delete(key)),
        ),
      )
      .then(() => self.clients.claim()),
  );
});

self.addEventListener("fetch", (event) => {
  const request = event.request;
  const requestUrl = new URL(request.url);
  if (request.method !== "GET" || requestUrl.origin !== self.location.origin) return;

  if (request.mode === "navigate") {
    event.respondWith(
      fetch(request)
        .then((response) => {
          if (response.ok) {
            caches.open(CACHE_NAME).then((cache) => cache.put(APP_SHELL_URL, response.clone()));
          }
          return response;
        })
        .catch(() => caches.match(APP_SHELL_URL).then((cached) => cached || Response.error())),
    );
    return;
  }

  event.respondWith(caches.match(request).then((cached) => cached || fetch(request)));
});
