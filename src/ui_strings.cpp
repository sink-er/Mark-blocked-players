// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// 游戏语言 / 界面文案：读 GameUserSettings.ini + 17 种语言的文案表。
#include "ui_strings.hpp"

#include <fstream>

namespace mbpid
{

namespace
{

auto read_game_language() -> std::string
{
    const std::filesystem::path root = game_config_directory();
    const wchar_t* subdirs[] = { L"WindowsNoEditor", L"Windows" };

    for (const wchar_t* subdir : subdirs)
    {
        std::ifstream in(root / subdir / L"GameUserSettings.ini", std::ios::binary);
        if (!in.is_open()) continue;

        bool internationalization = false;
        std::string line;
        while (std::getline(in, line))
        {
            // 跳过 UTF-8 BOM
            if (line.size() >= 3
                && static_cast<unsigned char>(line[0]) == 0xEF
                && static_cast<unsigned char>(line[1]) == 0xBB
                && static_cast<unsigned char>(line[2]) == 0xBF)
            {
                line.erase(0, 3);
            }
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line == "[Internationalization]")
            {
                internationalization = true;
                continue;
            }
            if (!line.empty() && line[0] == '[')
            {
                internationalization = false;
                continue;
            }
            if (!internationalization) continue;

            if (line.rfind("Language=", 0) == 0 || line.rfind("Locale=", 0) == 0)
            {
                const std::string value = trim_ascii(line.substr(line.find('=') + 1));
                if (!value.empty()) return value;
            }
        }
    }
    return "en";
}

auto normalize_language(std::string code) -> std::string
{
    code = lower_ascii(trim_ascii(code));
    for (char& c : code)
    {
        if (c == '_') c = '-';
    }

    if (code.rfind("zh-cn", 0) == 0 || code.rfind("zh-hans", 0) == 0) return "zh-hans";
    if (code.rfind("zh-tw", 0) == 0 || code.rfind("zh-hant", 0) == 0) return "zh-hant";
    if (code.rfind("es-419", 0) == 0) return "es-419";
    if (code.rfind("pt", 0) == 0) return "pt-br";
    if (code.rfind("es", 0) == 0) return "es";

    const auto dash = code.find('-');
    return dash == std::string::npos ? code : code.substr(0, dash);
}

// 规范化后的语言码，例如 en / zh-hans / pt-br（仅本模块内部使用）
auto ui_language() -> const std::string&
{
    static const std::string language = normalize_language(read_game_language());
    return language;
}

} // namespace

auto ui_strings() -> const UiStrings&
{
    static const UiStrings strings = [] {
        const std::string& lang = ui_language();
        auto make = [](const wchar_t* tag, const wchar_t* profile,
                       const wchar_t* button, const wchar_t* title,
                       const wchar_t* host, const wchar_t* level,
                       const wchar_t* scout, const wchar_t* engineer,
                       const wchar_t* driller, const wchar_t* gunner) -> UiStrings {
            return UiStrings{tag, profile, button, title, host, level,
                             {scout, engineer, driller, gunner}};
        };
        // Deep Rock Galactic 的 17 种界面语言；未知语言回退英文。
        if (lang == "en") return make(L"[Blocked Player]", L"Profile", L"Last Match Players", L"Previous Match Players", L"Host", L"Lv. ", L"Scout", L"Engineer", L"Driller", L"Gunner");
        if (lang == "fr") return make(L"[Joueur bloqu\u00E9]", L"Profil", L"\u00C9quipe pr\u00E9c\u00E9dente", L"Joueurs de la partie pr\u00E9c\u00E9dente", L"H\u00F4te", L"Niv. ", L"\u00C9claireur", L"Ing\u00E9nieur", L"Foreur", L"Tireur");
        if (lang == "de") return make(L"[Blockierter Spieler]", L"Profil", L"Letztes Team", L"Spieler der letzten Runde", L"Host", L"Stufe ", L"Sp\u00E4her", L"Ingenieur", L"Bohrer", L"Sch\u00FCtze");
        if (lang == "es" || lang == "es-419") return make(L"[Jugador bloqueado]", L"Perfil", L"Equipo anterior", L"Jugadores de la partida anterior", L"Anfitri\u00F3n", L"Niv. ", L"Explorador", L"Ingeniero", L"Perforador", L"Artillero");
        if (lang == "pl") return make(L"[Zablokowany gracz]", L"Profil", L"Poprzednia dru\u017Cyna", L"Gracze z poprzedniej gry", L"Gospodarz", L"Poz. ", L"Zwiadowca", L"In\u017Cynier", L"Wiertacz", L"Strzelec");
        if (lang == "pt-br") return make(L"[Jogador bloqueado]", L"Perfil", L"Equipe anterior", L"Jogadores da partida anterior", L"Anfitri\u00E3o", L"N\u00EDv. ", L"Escoteiro", L"Engenheiro", L"Perfurador", L"Artilheiro");
        if (lang == "ru") return make(L"[\u0417\u0430\u0431\u043B\u043E\u043A\u0438\u0440\u043E\u0432\u0430\u043D\u043D\u044B\u0439 \u0438\u0433\u0440\u043E\u043A]", L"\u041F\u0440\u043E\u0444\u0438\u043B\u044C", L"\u041F\u0440\u043E\u0448\u043B\u0430\u044F \u043A\u043E\u043C\u0430\u043D\u0434\u0430", L"\u0418\u0433\u0440\u043E\u043A\u0438 \u043F\u0440\u043E\u0448\u043B\u043E\u0439 \u0438\u0433\u0440\u044B", L"\u0425\u043E\u0441\u0442", L"\u0423\u0440. ", L"\u0420\u0430\u0437\u0432\u0435\u0434\u0447\u0438\u043A", L"\u0418\u043D\u0436\u0435\u043D\u0435\u0440", L"\u0411\u0443\u0440\u0438\u043B\u044C\u0449\u0438\u043A", L"\u0421\u0442\u0440\u0435\u043B\u043E\u043A");
        if (lang == "zh-hans") return make(L"[\u5DF2\u5C4F\u853D\u73A9\u5BB6]", L"\u4E3B\u9875", L"\u4E0A\u5C40\u73A9\u5BB6\u4FE1\u606F", L"\u4E0A\u5C40\u73A9\u5BB6\u4FE1\u606F", L"\u623F\u4E3B", L"\u7B49\u7EA7 ", L"\u4FA6\u5BDF\u5175", L"\u5DE5\u7A0B\u5E08", L"\u94BB\u673A\u624B", L"\u67AA\u624B");
        if (lang == "zh-hant") return make(L"[\u5DF2\u5C01\u9396\u73A9\u5BB6]", L"\u500B\u4EBA\u6A94\u6848", L"\u4E0A\u5C40\u73A9\u5BB6\u8CC7\u8A0A", L"\u4E0A\u5C40\u73A9\u5BB6\u8CC7\u8A0A", L"\u623F\u4E3B", L"\u7B49\u7D1A ", L"\u5075\u5BDF\u5175", L"\u5DE5\u7A0B\u5E2B", L"\u94BB\u6A5F\u624B", L"\u69CD\u624B");
        if (lang == "uk") return make(L"[\u0417\u0430\u0431\u043B\u043E\u043A\u043E\u0432\u0430\u043D\u0438\u0439 \u0433\u0440\u0430\u0432\u0435\u0446\u044C]", L"\u041F\u0440\u043E\u0444\u0456\u043B\u044C", L"\u041C\u0438\u043D\u0443\u043B\u0430 \u043A\u043E\u043C\u0430\u043D\u0434\u0430", L"\u0413\u0440\u0430\u0432\u0446\u0456 \u043C\u0438\u043D\u0443\u043B\u043E\u0457 \u0433\u0440\u0438", L"\u0425\u043E\u0441\u0442", L"\u0420\u0456\u0432. ", L"\u0420\u043E\u0437\u0432\u0456\u0434\u043D\u0438\u043A", L"\u0406\u043D\u0436\u0435\u043D\u0435\u0440", L"\u0411\u0443\u0440\u0438\u043B\u044C\u043D\u0438\u043A", L"\u0421\u0442\u0440\u0456\u043B\u0435\u0446\u044C");
        if (lang == "it") return make(L"[Giocatore bloccato]", L"Profilo", L"Squadra precedente", L"Giocatori della partita precedente", L"Host", L"Liv. ", L"Esploratore", L"Ingegnere", L"Trivellatore", L"Artigliere");
        if (lang == "ja") return make(L"[\u30D6\u30ED\u30C3\u30AF\u3057\u305F\u30D7\u30EC\u30A4\u30E4\u30FC]", L"\u30D7\u30ED\u30D5\u30A3\u30FC\u30EB", L"\u524D\u56DE\u306E\u30C1\u30FC\u30E0", L"\u524D\u56DE\u306E\u30D7\u30EC\u30A4\u30E4\u30FC", L"\u30DB\u30B9\u30C8", L"Lv. ", L"\u30B9\u30AB\u30A6\u30C8", L"\u30A8\u30F3\u30B8\u30CB\u30A2", L"\u30C9\u30EA\u30E9\u30FC", L"\u30AC\u30F3\u30CA\u30FC");
        if (lang == "ko") return make(L"[\uCC28\uB2E8\uD55C \uD504\uB808\uC774\uC5B4]", L"\uD504\uB85C\uD544", L"\uC774\uC804 \uD300", L"\uC9C0\uB09C \uAC8C\uC784 \uD50C\uB808\uC774\uC5B4", L"\uD638\uC2A4\uD2B8", L"Lv. ", L"\uC2A4\uCE74\uC6B0\uD2B8", L"\uC5D4\uC9C0\uB2C8\uC5B4", L"\uB4DC\uB9B4\uB7EC", L"\uAC70\uB108");
        if (lang == "tr") return make(L"[Engellenen Oyuncu]", L"Profil", L"\u00D6nceki Tak\u0131m", L"\u00D6nceki Ma\u00E7 Oyuncular\u0131", L"Ev Sahibi", L"Sv. ", L"\u0130zci", L"M\u00FChendis", L"Delici", L"Ni\u015Fanc\u0131");
        if (lang == "hu") return make(L"[Letiltott j\u00E1t\u00E9kos]", L"Profil", L"El\u0151z\u0151 csapat", L"El\u0151z\u0151 j\u00E1t\u00E9k j\u00E1t\u00E9kosai", L"H\u00E1zigazda", L"Szint ", L"Felder\u00EDt\u0151", L"M\u00E9rn\u00F6k", L"F\u00FAr\u00F3", L"L\u00F6v\u00E9sz");
        if (lang == "ro") return make(L"[Juc\u0103tor blocat]", L"Profil", L"Echipa anterioar\u0103", L"Juc\u0103torii meciului anterior", L"Gazd\u0103", L"Niv. ", L"Cerceta\u0219", L"Inginer", L"Forator", L"Pu\u0219ca\u0219");
        return make(L"[Blocked Player]", L"Profile", L"Last Match Players", L"Previous Match Players", L"Host", L"Lv. ", L"Scout", L"Engineer", L"Driller", L"Gunner");
    }();
    return strings;
}

} // namespace mbpid
