import { text } from "./language.js";

for (const link of document.querySelectorAll(".download-button")) {
  link.addEventListener("click", () => {
    link.dataset.text = "downloadAgain";
    link.textContent = text("downloadAgain");
  });
}
