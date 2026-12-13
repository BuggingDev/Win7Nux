const api = browser;
const turkish = navigator.language.toLowerCase().startsWith("tr");
const words = (english, turkishText) => turkish ? turkishText : english;
const pageButton = document.getElementById("page");
const tabsButton = document.getElementById("tabs");
const message = document.getElementById("message");
document.documentElement.lang = turkish ? "tr" : "en";
const labels = {
    "tools-title": ["Browser tools", "Tarayıcı araçları"],
    "share-title": ["Share with Run7", "Run7 ile paylaş"],
    "days-label": ["Days", "Gün sayısı"],
    "sessions-title": ["Saved sessions", "Kayıtlı oturumlar"],
    "tabs-title": ["Tab tools", "Sekme araçları"],
    "site-access": ["Allow Run7 to read this site when asked", "Run7 sorulduğunda bu siteyi okuyabilsin"],
    bookmarks: ["Share bookmarks", "Yer imlerini paylaş"],
    history: ["Share recent history", "Son ziyaretleri paylaş"],
    downloads: ["Share downloads", "İndirmeleri paylaş"],
    "selected-pages": ["Review selected pages", "Seçili sayfaları incele"],
    "save-session": ["Save this window", "Bu pencereyi kaydet"],
    "restore-session": ["Restore session", "Oturumu geri aç"],
    duplicates: ["Review duplicate tabs", "Yinelenen sekmeleri incele"],
    containers: ["Choose a container", "Kapsayıcı seç"],
    "open-container": ["Open this page in container", "Sayfayı kapsayıcıda aç"],
};
const byId = id => document.getElementById(id);
const isPage = url => /^https?:\/\//i.test(url ?? "");
for (const [id, label] of Object.entries(labels)) {
    byId(id).textContent = words(...label);
}
byId("session-name").placeholder = words("Session name", "Oturum adı");
byId("session-name").setAttribute("aria-label", byId("session-name").placeholder);
byId("sessions").setAttribute("aria-label", words("Saved session", "Kayıtlı oturum"));
byId("container-list").setAttribute("aria-label", words("Container", "Kapsayıcı"));
const lockable = [...document.querySelectorAll("button")];

pageButton.textContent = words("Share this page", "Bu sayfayı paylaş");
tabsButton.textContent = words("Share the open tabs", "Açık sekmeleri paylaş");

async function share(data, success) {
    const result = await api.runtime.sendNativeMessage("io.github.buggingdev.run7", data);
    if (!result?.ok) {
        throw new Error(result?.error ?? "Run7 returned no response.");
    }
    if (success) message.textContent = success;
}

function onClick(button, fn) {
    button.addEventListener("click", async () => {
        lockable.forEach(item => { item.disabled = true; });
        message.textContent = words("Working…", "İşleniyor…");
        try {
            await fn();
        } catch (error) {
            message.textContent = error.message;
        } finally {
            lockable.forEach(item => { item.disabled = false; });
        }
    });
}

onClick(pageButton, async () => {
    const [tab] = await api.tabs.query({ active: true, currentWindow: true });
    if (!tab || tab.incognito || !/^https?:\/\//.test(tab.url ?? "")) {
        throw new Error(words("Choose a web page.", "Bir web sayfası seç."));
    }
    const [{result}] = await api.scripting.executeScript({
        target: { tabId: tab.id },
        func: readPageContent,
    });
    if (!result?.text || result.url !== tab.url) {
        throw new Error(words("This page has no selectable text.", "Bu sayfada okunabilir metin bulunamadı."));
    }
    await share({kind: "page", ...result},
        words("Shared. Type “summarize this tab” in Run7.", "Paylaşıldı. Run7’ye “bu sekmeyi özetle” yaz."));
});

let activeOrigin;
api.tabs.query({active: true, currentWindow: true}).then(([tab]) => {
    if (!tab || tab.incognito || !isPage(tab.url)) return;
    const url = new URL(tab.url);
    activeOrigin = url.protocol + "//" + url.hostname + "/*";
    byId("site-access").hidden = false;
}).catch(() => {});

onClick(byId("site-access"), async () => {
    if (!activeOrigin || !await api.permissions.request({origins: [activeOrigin]})) {
        throw new Error(words("Site access was not granted.", "Siteye okuma izni verilmedi."));
    }
    message.textContent = words("Run7 can read the active page on this site when you ask.",
        "Artık Run7’den bu sitedeki açık sayfayı okumasını isteyebilirsin.");
});

async function permit(...permissions) {
    if (!await api.permissions.request({permissions})) {
        throw new Error(words("Permission is required.", "Bu işlem için izin gerekiyor."));
    }
}

let reviewedPages = [];
onClick(byId("selected-pages"), async () => {
    if (!reviewedPages.length) {
        await permit("tabs");
        reviewedPages = (await api.tabs.query({currentWindow: true, highlighted: true}))
            .filter(tab => !tab.incognito && isPage(tab.url)).slice(0, 8);
        if (!reviewedPages.length) throw new Error(words("Select web tabs first.", "Önce web sekmelerini seç."));
        byId("selected-pages").textContent = words("Share these pages", "Bu sayfaları paylaş");
        message.textContent = reviewedPages.map(tab => tab.title || tab.url).join(" · ");
        return;
    }
    const selected = reviewedPages;
    reviewedPages = [];
    byId("selected-pages").textContent = words(...labels["selected-pages"]);
    const origins = [...new Set(selected.map(tab => {
        const url = new URL(tab.url);
        return url.protocol + "//" + url.hostname + "/*";
    }))];
    if (!await api.permissions.request({origins})) {
        throw new Error(words("Page access is required.", "Sayfa erişimi gerekiyor."));
    }
    const items = [];
    for (const previous of selected) {
        try {
            const tab = await api.tabs.get(previous.id);
            if (tab.incognito || tab.url !== previous.url) continue;
            const [{result}] = await api.scripting.executeScript({
                target: {tabId: tab.id},
                func: () => (document.querySelector("article, main, [role=main]") ?? document.body)?.innerText?.trim().slice(0, 5000),
            });
            if (result) items.push({url: tab.url, title: tab.title, text: result});
        } catch (error) {
            console.debug("Run7 could not read a selected page", error);
        }
    }
    if (!items.length) throw new Error(words("No selected page could be read.", "Seçili sayfalar okunamadı."));
    await share({kind: "pages", items},
        words("Shared. Type “search shared pages” and a term.", "Paylaşıldı. Run7’ye “paylaşılan sayfalarda ara” ve arama sözcüğünü yaz."));
});

function bookmarkRows(nodes, folder = "", rows = []) {
    for (const node of nodes) {
        if (rows.length >= 96) break;
        if (node.url && isPage(node.url)) {
            rows.push({url: node.url, title: [folder, node.title].filter(Boolean).join(" / ")});
        } else if (node.children) {
            bookmarkRows(node.children, [folder, node.title].filter(Boolean).join(" / "), rows);
        }
    }
    return rows;
}

onClick(byId("bookmarks"), async () => {
    await permit("bookmarks");
    await share({kind: "bookmarks", items: bookmarkRows(await api.bookmarks.getTree())},
        words("Shared. Type “find bookmarks” in Run7.", "Paylaşıldı. Run7’ye “yer imleri” yaz."));
});

onClick(byId("history"), async () => {
    const days = byId("days").valueAsNumber;
    if (!Number.isInteger(days) || days < 1 || days > 90) {
        throw new Error(words("Choose 1 to 90 days.", "1 ile 90 arasında gün seç."));
    }
    await permit("history");
    const recent = await api.history.search({text: "", maxResults: 96, startTime: Date.now() - days * 86400000});
    const items = recent.filter(entry => isPage(entry.url)).map(({url, title}) => ({url, title}));
    await share({kind: "history", items},
        words("Shared. Type “browser history” in Run7.", "Paylaşıldı. Run7’ye “tarayıcı geçmişi” yaz."));
});

let downloadTimer;
async function publishDownloads(showStatus = false) {
    const recent = await api.downloads.search({limit: 64, orderBy: ["-startTime"]});
    const items = recent.filter(item => !item.incognito).map(item => ({
        title: (item.filename || "").split(/[/\\]/).pop() || item.url,
        url: item.finalUrl || item.url,
        path: item.state === "complete" && item.exists ? item.filename : "",
        detail: item.state === "in_progress" ? item.totalBytes > 0 ?
            Math.round(item.bytesReceived / item.totalBytes * 100) + "%" : item.bytesReceived + " B" : item.state,
    }));
    const status = words("Shared. Type “browser downloads” in Run7.", "Paylaşıldı. Run7’ye “tarayıcı indirmeleri” yaz.");
    await share({kind: "downloads", items}, showStatus ? status : "");
}

onClick(byId("downloads"), async () => {
    await permit("downloads");
    await publishDownloads(true);
    if (!downloadTimer) {
        downloadTimer = setInterval(() => publishDownloads().catch(() => {
            clearInterval(downloadTimer);
            downloadTimer = undefined;
        }), 4000);
    }
});

async function sessions() {
    const {savedSessions} = await api.storage.local.get("savedSessions");
    return Array.isArray(savedSessions) ? savedSessions : [];
}

async function displaySessions(selected) {
    byId("sessions").replaceChildren(...(await sessions()).map(({name}) => new Option(name, name, false, name === selected)));
}

onClick(byId("save-session"), async () => {
    const name = byId("session-name").value.trim();
    if (!name) throw new Error(words("Enter a session name.", "Bir oturum adı yaz."));
    await permit("tabs");
    const tabs = (await api.tabs.query({currentWindow: true}))
        .filter(tab => !tab.incognito && isPage(tab.url) && (!tab.cookieStoreId || tab.cookieStoreId === "firefox-default"))
        .slice(0, 50).map(({url, active}) => ({url, active}));
    if (!tabs.length) throw new Error(words("This window has no web tabs.", "Bu pencerede web sekmesi yok."));
    const previous = await sessions();
    await api.storage.local.set({savedSessions: [{name, tabs}, ...previous.filter(item => item.name !== name)].slice(0, 30)});
    await displaySessions(name);
    message.textContent = words("Session saved.", "Oturum kaydedildi.");
});

onClick(byId("restore-session"), async () => {
    const selected = (await sessions()).find(item => item.name === byId("sessions").value);
    const tabs = selected?.tabs.filter(tab => isPage(tab.url)) ?? [];
    if (!tabs.length) throw new Error(words("Choose a saved session.", "Kayıtlı bir oturum seç."));
    // A new window keeps the current session available if some pages fail.
    const restored = await api.windows.create({url: tabs.map(tab => tab.url)});
    const active = restored.tabs?.[tabs.findIndex(tab => tab.active)];
    if (active?.id !== undefined) await api.tabs.update(active.id, {active: true});
});

let duplicateSignature = "";
onClick(byId("duplicates"), async () => {
    await permit("tabs");
    const tabs = (await api.tabs.query({currentWindow: true})).sort((a, b) =>
        Number(b.pinned) - Number(a.pinned) || Number(b.active) - Number(a.active) || a.index - b.index);
    const seen = new Set();
    const close = [];
    for (const tab of tabs) {
        if (tab.incognito || !tab.cookieStoreId || !isPage(tab.url)) continue;
        const key = JSON.stringify([tab.cookieStoreId, tab.url]);
        if (seen.has(key) && !tab.pinned && !tab.active) close.push(tab);
        seen.add(key);
    }
    const signature = JSON.stringify(close.map(({id, url}) => [id, url]));
    if (close.length && signature === duplicateSignature) {
        await api.tabs.remove(close.map(tab => tab.id));
        duplicateSignature = "";
        byId("duplicates").textContent = words(...labels.duplicates);
        message.textContent = words("Duplicate tabs closed.", "Yinelenen sekmeler kapatıldı.");
        return;
    }
    duplicateSignature = close.length ? signature : "";
    byId("duplicates").textContent = close.length ? words("Close reviewed duplicates", "İncelenen kopyaları kapat") : words(...labels.duplicates);
    message.textContent = close.length ? close.map(tab => tab.title || tab.url).join(" · ") :
        words("No duplicate tabs in this window.", "Bu pencerede yinelenen sekme yok.");
});

onClick(byId("containers"), async () => {
    await permit("contextualIdentities", "cookies");
    const containers = await api.contextualIdentities.query({});
    if (!containers.length) throw new Error(words("No containers are available.", "Kullanılabilir kapsayıcı yok."));
    byId("container-list").replaceChildren(...containers.map(item => new Option(item.name, item.cookieStoreId)));
    byId("container-list").hidden = byId("open-container").hidden = false;
    message.textContent = "";
});

onClick(byId("open-container"), async () => {
    const [tab] = await api.tabs.query({active: true, currentWindow: true});
    if (!tab || tab.incognito || !isPage(tab.url)) {
        throw new Error(words("Choose a web page.", "Bir web sayfası seç."));
    }
    await api.tabs.create({url: tab.url, cookieStoreId: byId("container-list").value});
});

displaySessions().catch(error => { message.textContent = error.message; });

onClick(tabsButton, async () => {
    if (!await api.permissions.request({ permissions: ["tabs"] })) {
        message.textContent = words("Tab permission is required for this action.", "Bu işlem için sekme izni gerekiyor.");
        return;
    }
    const tabs = (await api.tabs.query({})).filter(tab => !tab.incognito && /^https?:\/\//.test(tab.url ?? ""))
        .slice(0, 96).map(tab => ({ id: tab.id, title: tab.title ?? "", url: tab.url }));
    const result = await api.runtime.sendMessage({kind: "share-tabs", tabs});
    if (!result?.ok) {
        throw new Error(result?.error ?? "Run7 returned no response.");
    }
    message.textContent = words("Shared. Search a tab title in Run7 to switch to it.",
        "Paylaşıldı. Sekmenin başlığını Run7’de aratarak sekmeye geçebilirsin.");
});
