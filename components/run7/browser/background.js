let nativePort;

browser.runtime.onMessage.addListener((message, sender) => {
    if (sender.url !== browser.runtime.getURL("popup.html") || message?.kind !== "share-tabs") {
        return undefined;
    }
    if (nativePort) {
        nativePort.disconnect();
    }
    const port = browser.runtime.connectNative("io.github.buggingdev.run7");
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
