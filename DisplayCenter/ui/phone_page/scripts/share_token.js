// History reads go straight from this browser to Supabase (loadHistory() in history_page.js)
// using a self-minted household share token, the same model web/plant-dashboard
// already uses - not the receiver's own private cloudApiToken, which never leaves
// the device.
const SHARE_API_BASE = "https://lyemomfpzkawqecpfufm.supabase.co/functions/v1/plant-dashboard";
let claimInfo = null;
let shareToken = null;

function shareTokenStorageKey() {
  return "msv2.shareToken." + ((claimInfo && claimInfo.receiverId) || "");
}

// Self-mints a household share token from this receiver's own claim info (already
// fetched locally via /claim, no cloud round-trip needed for that part) and caches
// it, mirroring the same share-token model web/plant-dashboard uses. Pass
// forceRefresh after a 401 to discard a revoked/stale cached token and mint a fresh one.
async function getOrMintShareToken(forceRefresh = false) {
  if (!forceRefresh && shareToken) return shareToken;

  const storageKey = shareTokenStorageKey();
  if (!forceRefresh) {
    const cached = localStorage.getItem(storageKey);
    if (cached) {
      shareToken = cached;
      return shareToken;
    }
  }

  const response = await fetch(SHARE_API_BASE + "/api/share-claim", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ receiverId: claimInfo.receiverId, claimCode: claimInfo.claimCode }),
  });
  const body = await response.json();
  if (!response.ok || !body.ok || !body.share?.share_token) {
    throw new Error(body.error || ("HTTP " + response.status));
  }

  shareToken = body.share.share_token;
  localStorage.setItem(storageKey, shareToken);
  return shareToken;
}
