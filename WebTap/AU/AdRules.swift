import Foundation

/// A starter ad and tracker blocklist, turned into the rule format the browser engine understands.
/// It covers the big ad networks and trackers; it is not a full community list.
enum AdRules {
    static let identifier = "webtap-ads-v1"

    /// Sites that are left alone by the network rules (YouTube's own ads are handled in the page script instead,
    /// because blocking its ad requests can stop the video from playing).
    static let untouched = ["*youtube.com", "*youtube-nocookie.com", "*googlevideo.com"]

    static let domains = [
        "doubleclick.net", "googlesyndication.com", "googleadservices.com", "googletagservices.com", "google-analytics.com",
        "googletagmanager.com", "adservice.google.com", "2mdn.net", "admob.com", "amazon-adsystem.com", "adnxs.com",
        "adsrvr.org", "taboola.com", "outbrain.com", "criteo.com", "criteo.net", "pubmatic.com", "rubiconproject.com",
        "openx.net", "casalemedia.com", "indexww.com", "scorecardresearch.com", "moatads.com", "quantserve.com",
        "quantcount.com", "zedo.com", "smartadserver.com", "yieldmo.com", "media.net", "advertising.com", "adtechus.com",
        "bidswitch.net", "sharethrough.com", "teads.tv", "adform.net", "adcolony.com", "applovin.com", "unityads.unity3d.com",
        "mopub.com", "inmobi.com", "chartboost.com", "vungle.com", "popads.net", "propellerads.com", "exoclick.com",
        "juicyads.com", "mgid.com", "revcontent.com", "adroll.com", "bluekai.com", "krxd.net", "demdex.net", "everesttech.net",
        "rlcdn.com", "tapad.com", "mathtag.com", "turn.com", "lijit.com", "sovrn.com", "gumgum.com", "triplelift.com",
        "33across.com", "spotxchange.com", "spotx.tv", "springserve.com", "contextweb.com", "smaato.net", "serving-sys.com",
        "adsafeprotected.com", "doubleverify.com", "hotjar.com", "mixpanel.com", "segment.io", "newrelic.com", "nr-data.net",
        "branch.io", "appsflyer.com", "adjust.com", "kochava.com", "facebook.net", "connect.facebook.net", "ads-twitter.com",
        "analytics.tiktok.com", "bat.bing.com", "clarity.ms", "yandexadexchange.net", "mc.yandex.ru", "adskeeper.co.uk",
        "onesignal.com", "pushwoosh.com", "zergnet.com", "buysellads.com", "carbonads.com", "carbonads.net", "adthrive.com",
        "mediavine.com", "ezoic.net", "ezodn.com", "pub.network", "a-mo.net", "omtrdc.net", "amplitude.com"
    ]

    static let hidden = ".adsbygoogle, ins.adsbygoogle, [id^='google_ads_iframe'], [id^='div-gpt-ad'], [data-ad-slot], "
        + "iframe[src*='doubleclick.net'], iframe[src*='googlesyndication.com'], [id^='taboola-'], .trc_related_container, "
        + ".OUTBRAIN, .ob-widget, .advertisement, .ad-banner, .adsbox"

    static func json() -> String {
        var rules: [[String: Any]] = []
        for domain in domains {
            let escaped = domain.replacingOccurrences(of: ".", with: "\\.")
            rules.append([
                "trigger": ["url-filter": "^https?://([^/:]+\\.)?" + escaped + "[/:]", "load-type": ["third-party"], "unless-domain": untouched],
                "action": ["type": "block"]
            ])
        }
        rules.append([
            "trigger": ["url-filter": ".*", "unless-domain": untouched],
            "action": ["type": "css-display-none", "selector": hidden]
        ])
        let data = (try? JSONSerialization.data(withJSONObject: rules)) ?? Data("[]".utf8)
        return String(data: data, encoding: .utf8) ?? "[]"
    }
}
