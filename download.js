import { text } from "./language.js?v=1.1.0-credit2";

for (const link of document.querySelectorAll(".download-button")) {
  link.addEventListener("click", () => {
    link.dataset.text = "downloadAgain";
    link.textContent = text("downloadAgain");
  });
}
