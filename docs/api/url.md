---
title: URL
description: "A URL and its components, as on the web (https://url.spec.whatwg.org)"
group: Essentials
products: [frontend, server]
---

# URL

A URL and its components, as on the web (https://url.spec.whatwg.org).

The components are `href`, `origin` (read-only), `protocol`, `username`, `password`, `host`, `hostname`, `port`, `pathname`, `search` and `hash`. Setting one changes the URL; a value that isn't valid for a component is ignored. `searchParams` is the `URLSearchParams` of the query: changing it changes the URL.

`URL.canParse(url, base)` tells if a URL is valid, and `URL.parse(url, base)` returns null instead of throwing.

```js
var url = new URL("../list?page=2#top", "https://example.org/app/index.nml");
console.log(url.href); // https://example.org/list?page=2#top
url.searchParams.set("page", "3");
url.hash = "";
console.log(String(url)); // https://example.org/list?page=3
```

## Constructor

### new URL()

```ts
new URL(url: string, base?: string)
```

Parse a URL. A `TypeError` is thrown when it isn't valid.

- `url`: The URL, absolute or relative to `base`
- `base`: What a relative URL is relative to

```js
var url = new URL("https://example.org:8080/a/b");
console.log(url.host, url.pathname);
```

See also: [`URLSearchParams`](urlsearchparams.md)
