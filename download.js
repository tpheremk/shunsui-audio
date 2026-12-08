import { text } from "./language.js?v=1.0.0-2";

for (const link of document.querySelectorAll(".download-button")) {
  link.addEventListener("click", () => {
    link.dataset.text = "downloadAgain";
    link.textContent = text("downloadAgain");
  });
}
