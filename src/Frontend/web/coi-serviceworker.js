/*! coi-serviceworker v0.1.7 - MIT License */
/*
  This service worker intercepts requests and response headers to provide Cross-Origin-Isolation
  without requiring server configuration. It allows for SharedArrayBuffer to be used in browsers.
*/
if (typeof window === "undefined") {
  self.addEventListener("install", () => self.skipWaiting());
  self.addEventListener("activate", (e) => e.waitUntil(self.clients.claim()));
  self.addEventListener("message", (e) => {
    if (e.data && e.data.type === "deregister") {
      self.registration
        .unregister()
        .then(() => self.clients.matchAll())
        .then((clients) => {
          clients.forEach((client) => client.navigate(client.url));
        });
    }
  });
  self.addEventListener("fetch", (e) => {
    if (e.request.cache === "only-if-cached" && e.request.mode !== "same-origin") return;
    e.respondWith(
      fetch(e.request)
        .then((res) => {
          if (res.status === 0) return res;
          const headers = new Headers(res.headers);
          headers.set("Cross-Origin-Embedder-Policy", "require-corp");
          headers.set("Cross-Origin-Opener-Policy", "same-origin");
          headers.set("Cross-Origin-Resource-Policy", "cross-origin");
          return new Response(res.body, {
            status: res.status,
            statusText: res.statusText,
            headers,
          });
        })
        .catch((err) => console.error(err))
    );
  });
} else {
  const shouldDeregister = () => new URL(window.location).searchParams.get("coi") === "false";
  const reloadOnce = () => {
    try {
      if (sessionStorage.getItem("coiReloaded")) return;
      sessionStorage.setItem("coiReloaded", "1");
    } catch (err) {
      return;
    }
    window.location.reload();
  };

  if (shouldDeregister()) {
    if ("serviceWorker" in navigator) {
      navigator.serviceWorker.getRegistration().then((reg) => {
        if (reg && reg.active) reg.active.postMessage({ type: "deregister" });
      }).catch(() => {});
    }
  } else if (window.crossOriginIsolated) {
    try {
      sessionStorage.removeItem("coiReloaded");
    } catch (err) {}
  } else if (window.isSecureContext && "serviceWorker" in navigator) {
    navigator.serviceWorker
      .register(window.document.currentScript.src)
      .then((reg) => {
        if (reg.active && !navigator.serviceWorker.controller) {
          reloadOnce();
        }
        reg.addEventListener("updatefound", () => {
          const worker = reg.installing;
          if (!worker) return;
          worker.addEventListener("statechange", () => {
            if (worker.state === "activated" && !navigator.serviceWorker.controller) {
              reloadOnce();
            }
          });
        });
      })
      .catch(() => {});
  }
}
