import { text } from "./language.js";

const button = document.querySelector("#windows-download");
const status = document.querySelector("#download-status");
const installerName = "Shunsui-Audio-Setup-1.0.0-Windows-x64.exe";
const installerHash = "1df6b28225992afa063f751f9480031023eb0c7cca691e2721bf8374c35c69e0";
const parts = [
  { path: "downloads/setup-1.0.0-windows-x64.part1.bin", bytes: 20971520 },
  { path: "downloads/setup-1.0.0-windows-x64.part2.bin", bytes: 13594112 },
];

async function fetchPart(part) {
  const response = await fetch(part.path);
  if (!response.ok) throw new Error("Installer data unavailable.");
  const buffer = await response.arrayBuffer();
  if (buffer.byteLength !== part.bytes) throw new Error("Incomplete installer data.");
  return new Uint8Array(buffer);
}

let installerUrl;
let downloadState = "idle";

function renderState() {
  const preparing = downloadState === "preparing";
  button.dataset.state = downloadState;
  button.textContent = text(downloadState === "idle" ? "windowsDownload" : downloadState + "Button");
  button.setAttribute("aria-busy", String(preparing));
  button.setAttribute("aria-disabled", String(preparing));
  status.textContent = downloadState === "idle" ? "" : text(downloadState);
}

document.addEventListener("shunsui-language-change", renderState);
renderState();
button.disabled = false;
button.addEventListener("click", async () => {
  if (downloadState === "preparing") return;
  downloadState = "preparing";
  renderState();

  try {
    if (!installerUrl) {
      const blobs = await Promise.all(parts.map(fetchPart));
      const installer = new Uint8Array(parts.reduce((size, part) => size + part.bytes, 0));
      let offset = 0;
      for (const blob of blobs) {
        installer.set(blob, offset);
        offset += blob.byteLength;
      }

      const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", installer));
      const hash = Array.from(digest, (byte) => byte.toString(16).padStart(2, "0")).join("");
      if (hash !== installerHash) throw new Error("Installer verification failed.");
      installerUrl = URL.createObjectURL(new Blob([installer], { type: "application/octet-stream" }));
    }

    const link = document.createElement("a");
    link.href = installerUrl;
    link.download = installerName;
    link.click();
    downloadState = "ready";
  } catch {
    downloadState = "error";
  } finally {
    renderState();
  }
});
