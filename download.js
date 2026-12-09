import { text } from "./language.js?v=1.1.0-credit";

for (const link of document.querySelectorAll(".download-button")) {
  link.addEventListener("click", () => {
    link.dataset.text = "downloadAgain";
    link.textContent = text("downloadAgain");
  });
}
