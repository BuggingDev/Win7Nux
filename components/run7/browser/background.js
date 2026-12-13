let nativePort;
let pagePort;
const nativeHost = "io.github.buggingdev.run7";

async function readActive(request) {
    const response = {kind: "reader-result", request};
    try {
        const [tab] = await browser.tabs.query({active: true, lastFocusedWindow: true});
        if (!tab || tab.incognito) {
            response.status = "no-page";
        } else if (!tab.url) {
            response.status = "permission";
        } else if (!/^https?:\/\//.test(tab.url)) {
            response.status = "no-page";
        } else {
            const url = new URL(tab.url);
            const origin = url.protocol + "//" + url.hostname + "/*";
            if (!await browser.permissions.contains({origins: [origin]})) {
                response.status = "permission";
            } else {
                const [{result}] = await browser.scripting.executeScript({target: {tabId: tab.id}, func: readPageContent});
                if (result?.text && result.url === tab.url) response.page = result;
                else response.status = "empty";
            }
        }
    } catch (error) {
        response.status = "error";
    }
    await browser.runtime.sendNativeMessage(nativeHost, response);
}

function connectReader() {
    if (pagePort) return;
    try {
        const port = browser.runtime.connectNative(nativeHost);
        pagePort = port;
        port.onMessage.addListener(message => {
            if (message.kind === "read-active" && /^[a-f0-9-]{36}$/.test(message.request)) {
                readActive(message.request).catch(error => console.debug("Run7 could not return the active page", error));
            }
        });
        port.onDisconnect.addListener(() => {
            if (pagePort === port) pagePort = undefined;
            setTimeout(connectReader, 1500);
        });
        port.postMessage({kind: "reader"});
    } catch (error) {
        pagePort = undefined;
        setTimeout(connectReader, 10000);
    }
}

connectReader();

browser.runtime.onMessage.addListener((message, sender) => {
    if (sender.url !== browser.runtime.getURL("popup.html") || message?.kind !== "share-tabs") {
        return undefined;
    }
    if (nativePort) {
        nativePort.disconnect();
    }
    const port = browser.runtime.connectNative(nativeHost);
    nativePort = port;
    return new Promise(resolve => {
        port.onDisconnect.addListener(() => {
            if (nativePort === port) {
                nativePort = undefined;
            }
            resolve({ok: false, error: port.error?.message ?? "The Run7 connection closed."});
        });
        port.onMessage.addListener(async reply => {
            if (reply.kind !== "activate") {
                resolve(reply);
                return;
            }
            try {
                const tab = await browser.tabs.get(reply.id);
                if (!tab.incognito && /^https?:\/\//.test(tab.url ?? "")) {
                    await browser.tabs.update(tab.id, {active: true});
                    await browser.windows.update(tab.windowId, {focused: true});
                }
            } catch (error) {
                console.debug("Run7 could not activate the shared tab", error);
            }
        });
        port.postMessage({kind: "tabs", live: true, tabs: message.tabs});
    });
});
