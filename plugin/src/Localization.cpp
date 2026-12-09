#include "Localization.h"
#include "AppPaths.h"

using namespace juce;

namespace ui
{
namespace
{
File preferenceFile()
{
    return shunsui::appDirectory().getChildFile ("language.txt");
}

constexpr const char* codes[] { "en", "fr", "ru" };

constexpr struct Translation
{
    const char* id;
    const char* labels[3];
} strings[] {
    { "mediaUrl", { "Media URL", "Lien du média", "Ссылка на аудио" } },
    { "pasteUrl", { "Paste a media URL", "Colle l’URL d’un média", "Вставь ссылку на аудио" } },
    { "paste", { "Paste", "Coller", "Вставить" } },
    { "download", { "Download", "Récupérer", "Скачать" } },
    { "cancel", { "Cancel", "Annuler", "Отмена" } },
    { "analyze", { "Key & BPM", "Tonalité et BPM", "Тональность и BPM" } },
    { "analyzeHelp", { "Estimate the key and tempo of the WAV", "Estimer la tonalité et le tempo du WAV", "Определить тональность и темп WAV" } },
    { "showWave", { "Show WAV", "Afficher le WAV", "Показать WAV" } },
    { "settings", { "Settings", "Réglages", "Настройки" } },
    { "history", { "History", "Historique", "История" } },
    { "historyClose", { "Close", "Fermer", "Закрыть" } },
    { "historySearch", { "Search title or artist", "Rechercher un titre ou un artiste", "Поиск по названию или артисту" } },
    { "allKeys", { "All keys", "Toutes les notes", "Все ноты" } },
    { "favorites", { "Favorites", "Favoris", "Избранное" } },
    { "addFavorite", { "Add to favorites", "Ajouter aux favoris", "Добавить в избранное" } },
    { "removeFavorite", { "Remove from favorites", "Retirer des favoris", "Удалить из избранного" } },
    { "historyEmpty", { "Your downloaded WAVs will appear here.", "Tes WAV téléchargés apparaîtront ici.", "Здесь появятся скачанные WAV-файлы." } },
    { "historyNoMatches", { "No WAVs match these filters.", "Aucun WAV ne correspond aux filtres.", "По этим фильтрам ничего не найдено." } },
    { "language", { "Language", "Langue", "Язык" } },
    { "light", { "Light theme", "Thème clair", "Светлая тема" } },
    { "dark", { "Dark theme", "Thème nuit", "Тёмная тема" } },
    { "platform", { "platform", "plateforme", "платформа" } },
    { "title", { "title", "titre", "название" } },
    { "artist", { "artist", "artiste", "исполнитель" } },
    { "waveTitle", { "Draggable WAV", "Fichier WAV à glisser", "WAV для перетаскивания" } },
    { "waveHelp", { "Drag into the Playlist or double-click to locate the WAV.", "Glisse le WAV dans la Playlist ou double-clique pour le retrouver.", "Перетащи WAV в плейлист или дважды щёлкни, чтобы найти файл." } },
    { "wavePlaceholder", { "Your WAV will appear here", "Ton WAV apparaîtra ici", "Здесь появится твой WAV" } },
    { "dragWave", { "Drag the file into the Playlist", "Glisse le fichier dans la Playlist", "Перетащи файл в плейлист" } },
    { "keyLabel", { "Key", "Tonalité", "Тональность" } },
    { "noEstimate", { "Key and BPM could not be estimated.", "Tonalité et BPM indéterminés.", "Не удалось определить тональность и BPM." } },
    { "youtubeSource", { "Source: YouTube", "Source YouTube", "Источник: YouTube" } },
    { "localFile", { "Local file", "Fichier local", "Локальный файл" } },
    { "starting", { "Starting…", "Démarrage…", "Запуск…" } },
    { "resolving", { "Reading the link…", "Lecture du lien…", "Чтение ссылки…" } },
    { "searching", { "Finding the matching version on YouTube…", "Recherche de la version correspondante sur YouTube…", "Поиск нужной версии на YouTube…" } },
    { "downloading", { "Downloading audio…", "Téléchargement de l’audio…", "Скачивание аудио…" } },
    { "converting", { "Converting to WAV…", "Conversion en WAV…", "Преобразование в WAV…" } },
    { "analyzing", { "Analyzing key and BPM…", "Analyse de la tonalité et du BPM…", "Определение тональности и BPM…" } },
    { "cancelled", { "Cancelled.", "Opération annulée.", "Операция отменена." } },
    { "invalidUrl", { "Paste a complete media URL.", "Colle une URL complète vers un média.", "Вставь полную ссылку на аудио или видео." } },
    { "invalidProtocol", { "Use an HTTPS or HTTP link from the platform.", "Utilise un lien HTTPS ou HTTP de la plateforme.", "Используй HTTPS- или HTTP-ссылку на платформу." } },
    { "youtubeLink", { "Paste a link to a YouTube video.", "Colle un lien vers une vidéo YouTube.", "Вставь ссылку на видео YouTube." } },
    { "soundcloudLink", { "Paste a link to a SoundCloud track.", "Colle un lien SoundCloud vers une piste.", "Вставь ссылку на трек SoundCloud." } },
    { "tiktokLink", { "Paste a link to a TikTok video.", "Colle un lien vers une vidéo TikTok.", "Вставь ссылку на видео TikTok." } },
    { "spotifyLink", { "Paste a link to a Spotify track.", "Colle un lien Spotify vers un morceau.", "Вставь ссылку на трек Spotify." } },
    { "appleLink", { "Paste a link to a specific Apple Music track.", "Colle un lien Apple Music vers un morceau précis.", "Вставь ссылку на конкретный трек Apple Music." } },
    { "unknownPlatform", { "Unknown platform.", "Plateforme inconnue.", "Неизвестная платформа." } },
    { "spotifyShortLink", { "Use the full open.spotify.com link.", "Essaie le lien complet open.spotify.com.", "Используй полную ссылку open.spotify.com." } },
    { "spotifyUnavailable", { "This Spotify track is unavailable.", "Ce morceau Spotify est indisponible.", "Этот трек Spotify недоступен." } },
    { "spotifyMetadata", { "Spotify returned incomplete track details.", "Les informations du morceau Spotify sont incomplètes.", "Spotify вернул неполные данные о треке." } },
    { "appleUnavailable", { "This Apple Music track is unavailable.", "Ce morceau Apple Music est indisponible.", "Этот трек Apple Music недоступен." } },
    { "appleMetadata", { "Apple Music returned incomplete track details.", "Les informations du morceau Apple Music sont incomplètes.", "Apple Music вернул неполные данные о треке." } },
    { "noMatchingSource", { "No matching YouTube source was found.", "Aucune source YouTube correspondante trouvée.", "Подходящая версия на YouTube не найдена." } },
    { "timeout", { "The operation timed out.", "Le délai de traitement a été dépassé.", "Превышено время ожидания." } },
    { "toolStartError", { "Could not start the required tool.", "Impossible de démarrer l’outil requis.", "Не удалось запустить нужный инструмент." } },
    { "toolError", { "Audio processing failed. Try again.", "Le traitement de l’audio a échoué. Réessaie.", "Ошибка обработки аудио. Попробуй ещё раз." } },
    { "noAudio", { "No audio found. Check access and the 512 MB limit.", "Aucun audio. Vérifie l’accès et la limite de 512 Mo.", "Аудио не найдено. Проверь доступ и лимит 512 МБ." } },
    { "emptyAudio", { "This file has no usable audio.", "Ce fichier ne contient pas d’audio exploitable.", "В файле нет пригодного аудио." } },
    { "fileNameError", { "No file name is available.", "Aucun nom de fichier disponible.", "Не удалось подобрать имя файла." } },
    { "wavMissing", { "The downloaded WAV is missing.", "Le WAV téléchargé est introuvable.", "Скачанный WAV не найден." } },
    { "analysisError", { "Could not analyze this WAV.", "Impossible d’analyser ce WAV.", "Не удалось проанализировать этот WAV." } },
    { "ffmpegMissing", { "FFmpeg is missing. Run Shunsui Audio Setup.", "FFmpeg est introuvable. Relance l’installeur de Shunsui Audio.", "FFmpeg не найден. Запусти установщик Shunsui Audio." } },
    { "downloaderMissing", { "yt-dlp is missing. Run Shunsui Audio Setup.", "yt-dlp est introuvable. Relance l’installeur de Shunsui Audio.", "yt-dlp не найден. Запусти установщик Shunsui Audio." } },
    { "nodeMissing", { "Node.js is missing. Run Shunsui Audio Setup.", "Node.js est introuvable. Relance l’installeur de Shunsui Audio.", "Node.js не найден. Запусти установщик Shunsui Audio." } },
    { "engineMissing", { "The engine is incomplete. Reinstall Shunsui Audio.", "Le moteur est incomplet. Réinstalle Shunsui Audio.", "Компоненты повреждены. Переустанови Shunsui Audio." } },
    { "workFolderError", { "Could not create the working folder.", "Impossible de créer le dossier de travail.", "Не удалось создать рабочую папку." } },
    { "engineStartError", { "Could not start the audio engine.", "Impossible de démarrer le moteur audio.", "Не удалось запустить аудиодвижок." } },
    { "engineLogError", { "Could not open the engine log.", "Impossible d’ouvrir le journal du moteur.", "Не удалось открыть журнал аудиодвижка." } },
    { "engineStopped", { "Engine stopped. Try again.", "Le moteur s’est interrompu. Réessaie.", "Аудиодвижок остановился. Попробуй ещё раз." } },
    { "engineError", { "Audio operation failed. Try again.", "L’opération audio a échoué. Réessaie.", "Ошибка обработки. Попробуй ещё раз." } },
    { "preferenceError", { "The language preference could not be saved.", "Impossible d’enregistrer la langue choisie.", "Не удалось сохранить выбранный язык." } },
};
}

Language savedLanguage()
{
    const auto code = preferenceFile().loadFileAsString().trim();
    return code == "fr" ? Language::french : code == "ru" ? Language::russian : Language::english;
}

bool saveLanguage (Language language)
{
    const auto file = preferenceFile();
    return file.getParentDirectory().createDirectory().wasOk() && file.replaceWithText (codes[static_cast<int> (language)]);
}

String text (Language language, StringRef id)
{
    if (id.isEmpty()) return {};
    for (const auto& item : strings)
        if (id == StringRef (item.id)) return String::fromUTF8 (item.labels[static_cast<int> (language)]);
    return {};
}

namespace
{
double alternateBpm (int detected)
{
    if (detected >= 180) return detected / 2.0;
    if (detected > 0 && detected < 90) return detected * 2.0;
    return 0;
}
}

String bpmValues (Language language, int detected)
{
    if (detected <= 0) return {};
    auto label = String (detected);
    const auto alternate = alternateBpm (detected);
    if (alternate == 0) return label;

    const auto whole = static_cast<int> (alternate);
    label += " / " + String (whole);
    if (alternate != whole) label += language == Language::english ? ".5" : ",5";
    return label;
}

bool matchesBpm (int detected, double query)
{
    return query > 0 && (detected == query || alternateBpm (detected) == query);
}
}
