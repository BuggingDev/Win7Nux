const api = browser;
const turkish = navigator.language.toLowerCase().startsWith("tr");
const words = (english, turkishText) => turkish ? turkishText : english;
const pageButton = document.getElementById("page");
const tabsButton = document.getElementById("tabs");
const message = document.getElementById("message");

pageButton.textContent = words("Share this page", "Bu sayfayı paylaş");
tabsButton.textContent = words("Share the open tabs", "Açık sekmeleri paylaş");

async function share(data, success) {
    const result = await api.runtime.sendNativeMessage("io.github.buggingdev.run7", data);
    if (!result?.ok) {
        throw new Error(result?.error ?? "Run7 returned no response.");
    }
    message.textContent = success;
}

function onClick(button, fn) {
    button.addEventListener("click", async () => {
        pageButton.disabled = tabsButton.disabled = true;
        message.textContent = words("Sharing…", "Paylaşılıyor…");
        try {
            await fn();
        } catch (error) {
            message.textContent = error.message;
        } finally {
            pageButton.disabled = tabsButton.disabled = false;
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
        func: () => {
            const selection = window.getSelection()?.toString().trim();
            const article = document.querySelector("article, main, [role=main]") ?? document.body;
            return (selection || article?.innerText || "").trim().slice(0, 19000);
        }
    });
    if (!result) {
        throw new Error(words("This page has no selectable text.", "Bu sayfada okunabilir metin bulunamadı."));
    }
    await share({kind: "page", title: tab.title, url: tab.url, text: result},
        words("Shared. Type “summarize this tab” in Run7.", "Paylaşıldı. Run7’ye “bu sekmeyi özetle” yaz."));
});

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
