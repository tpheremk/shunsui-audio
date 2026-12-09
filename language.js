const messages = {
  en: {
    description: "Download Shunsui Audio, a VST3 that turns links into WAV files you can drop into your DAW.",
    maker: "by tpheremk (and a huge design inspo from tinyant)",
    navDownload: "Downloads",
    language: "Site language",
    tagline: "Turn links into WAVs and drop them into your DAW",
    heroDownload: "Download Shunsui Audio",
    github: "View on GitHub",
    previewAlt: "Shunsui Audio VST3 in night mode, with a link field and a cassette-shaped WAV export area",
    supported: "Supported links",
    matching: "For Spotify and Apple Music tracks, Shunsui Audio looks for a matching version on YouTube.",
    get: "Get Shunsui Audio",
    windowsInfo: "64-bit installer (.exe)",
    version: "Setup v1.1.0 / 44.2 MB",
    windowsDownload: "Download for Windows",
    macInfo: "macOS 14+ · Apple Silicon and Intel",
    macVersion: "Setup v1.1.0 / 71.2 MB",
    macDownload: "Download for macOS",
    downloadAgain: "Download again",
  },
  fr: {
    description: "Télécharge Shunsui Audio, un VST3 qui transforme tes liens en fichiers WAV à glisser dans ton DAW.",
    maker: "par tpheremk (and a huge design inspo from tinyant)",
    navDownload: "Téléchargements",
    language: "Langue du site",
    tagline: "Transforme tes liens en WAV et glisse-les dans ton DAW",
    heroDownload: "Télécharger Shunsui Audio",
    github: "Voir sur GitHub",
    previewAlt: "Shunsui Audio VST3 en mode nuit, avec un champ pour coller un lien et une cassette pour exporter le WAV",
    supported: "Liens pris en charge",
    matching: "Pour les titres Spotify et Apple Music, Shunsui Audio recherche une version correspondante sur YouTube.",
    get: "Télécharger Shunsui Audio",
    windowsInfo: "Installeur 64 bits (.exe)",
    version: "Version 1.1.0 / 44,2 Mo",
    windowsDownload: "Télécharger pour Windows",
    macInfo: "macOS 14+ · Apple Silicon et Intel",
    macVersion: "Version 1.1.0 / 71,2 Mo",
    macDownload: "Télécharger pour macOS",
    downloadAgain: "Télécharger à nouveau",
  },
  ru: {
    description: "Скачайте Shunsui Audio — плагин VST3 для экспорта аудио по ссылке в WAV и переноса файлов в DAW.",
    maker: "от tpheremk (and a huge design inspo from tinyant)",
    navDownload: "Загрузки",
    language: "Язык сайта",
    tagline: "Превращайте ссылки в WAV и перетаскивайте файлы в свою DAW",
    heroDownload: "Скачать Shunsui Audio",
    github: "Открыть на GitHub",
    previewAlt: "Shunsui Audio VST3 в тёмной теме, с полем для ссылки и кассетой для экспорта WAV",
    supported: "Поддерживаемые ссылки",
    matching: "Для треков из Spotify и Apple Music Shunsui Audio ищет подходящую версию на YouTube.",
    get: "Скачать Shunsui Audio",
    windowsInfo: "64-разрядный установщик (.exe)",
    version: "Версия 1.1.0 / 44,2 МБ",
    windowsDownload: "Скачать для Windows",
    macInfo: "macOS 14+ · Apple Silicon и Intel",
    macVersion: "Версия 1.1.0 / 71,2 МБ",
    macDownload: "Скачать для macOS",
    downloadAgain: "Скачать ещё раз",
  },
};

const previewPaths = { en: "assets/plugin-en.webp", fr: "assets/plugin.webp", ru: "assets/plugin-ru.webp" };
const selector = document.querySelector("#site-language");
const preferenceKey = "shunsui-site-language";
let language = "en";

export function text(key) {
  return messages[language][key] ?? messages.en[key];
}

function chooseLanguage(next) {
  language = Object.hasOwn(messages, next) ? next : "en";
  document.documentElement.lang = language;
  selector.value = language;

  for (const element of document.querySelectorAll("[data-text]")) {
    const label = text(element.dataset.text);
    if (label !== undefined) element.textContent = label;
  }
  for (const [attribute, key] of [["content", "content"], ["alt", "alt"], ["aria-label", "ariaLabel"]]) {
    for (const element of document.querySelectorAll("[data-" + attribute + "]")) {
      const label = text(element.dataset[key]);
      if (label !== undefined) element.setAttribute(attribute, label);
    }
  }

  const preview = document.querySelector("#plugin-preview");
  if (preview.getAttribute("src") !== previewPaths[language]) preview.src = previewPaths[language];
}

let preference;
try {
  preference = window.localStorage.getItem(preferenceKey);
} catch {
  // Language detection still works when storage is disabled.
}
const browserLanguage = (navigator.language || "").toLowerCase().split("-")[0];
chooseLanguage(preference || browserLanguage);
selector.hidden = false;
selector.addEventListener("change", () => {
  chooseLanguage(selector.value);
  if (window.matchMedia("(prefers-reduced-motion: no-preference)").matches) {
    selector.animate([{ transform: "translateY(2px)" }, { transform: "translateY(0)" }],
      { duration: 160, easing: "ease-out" });
  }
  try {
    window.localStorage.setItem(preferenceKey, language);
  } catch {
    // The chosen language remains active for the current page.
  }
});
