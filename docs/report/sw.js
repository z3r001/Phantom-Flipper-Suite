// Keeps the page of the report on the phone, so that a tag can be read where there is no network. It never sees a report: what follows the
// "#" of an address does not reach a service worker either.
const STORE = "report-2";
const FILES = ["./", "report.js"];

self.addEventListener("install", (event) => {
  event.waitUntil(caches.open(STORE).then((store) => store.addAll(FILES)).then(() => self.skipWaiting()));
});

self.addEventListener("activate", (event) => {
  event.waitUntil(caches.keys().then((names) => Promise.all(names.filter((name) => name.startsWith("report-") && name !== STORE).map((name) => caches.delete(name)))).then(() => self.clients.claim()));
});

// The network first, so a new version of the page is never kept back; the copy when there is none.
self.addEventListener("fetch", (event) => {
  if (event.request.method !== "GET" || !event.request.url.startsWith(self.registration.scope)) return;
  event.respondWith(fetch(event.request).then((answer) => {
    if (answer.ok) {
      const copy = answer.clone();
      event.waitUntil(caches.open(STORE).then((store) => store.put(event.request, copy)));
    }
    return answer;
  }).catch(() => caches.match(event.request, { ignoreSearch: true })));
});
