// Serialized by scripting.executeScript, so this has no external dependencies.
function readPageContent() {
    const selection = window.getSelection()?.toString().trim();
    const main = document.querySelector("article, main, [role=main], ytd-browse, ytd-watch-flexy") ?? document.body;
    let text = selection || main?.innerText?.trim() || "";
    if (!selection && /(^|\.)youtube\.com$/.test(location.hostname)) {
        const entries = new Map();
        const links = main?.querySelectorAll([
            "a#video-title",
            "a#video-title-link",
            "yt-lockup-view-model a.ytLockupMetadataViewModelTitle",
            "ytd-rich-item-renderer a[href^='/shorts/']",
        ].join(",")) ?? [];
        for (const anchor of links) {
            const title = anchor.textContent?.trim() || anchor.getAttribute("aria-label");
            if (!title || !URL.canParse(anchor.href)) continue;
            const url = new URL(anchor.href);
            if (!/(^|\.)youtube\.com$/.test(url.hostname) ||
                !(/^\/(shorts|live)\//.test(url.pathname) || (url.pathname === "/watch" && url.searchParams.has("v")))) {
                continue;
            }
            const key = url.searchParams.get("v") || url.pathname;
            if (entries.has(key)) continue;
            const card = anchor.closest("yt-lockup-view-model, ytd-rich-item-renderer, ytd-grid-video-renderer, ytd-video-renderer");
            const detail = card?.querySelector("#metadata-line, yt-content-metadata-view-model, #metadata")
                ?.innerText?.replace(/\s+/g, " ").trim();
            const link = url.pathname === "/watch" ? url.origin + "/watch?v=" + encodeURIComponent(key) : url.origin + url.pathname;
            entries.set(key, [title, detail, link].filter(Boolean).join(" · "));
            if (entries.size === 24) break;
        }
        if (entries.size) text = Array.from(entries.values()).join("\n") + "\n\n" + text;
    }
    return {url: location.href, title: document.title, text: text.slice(0, 19000)};
}
