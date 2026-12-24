# UI translations

MBPId localizes the server-list tag, the profile button, and the ESC last-match window:

- the server-list tag appended after the region: `[Blocked Player]`
- the profile button in the ESC player list: `Profile`
- the ESC top-bar entry and popup title: `Previous Match Players`
- the popup's host tag, level prefix, and four role names

The language is read from the game's own configuration:

```
<game>/FSD/Saved/Config/WindowsNoEditor/GameUserSettings.ini
[Internationalization]
Language=...
```

Language changes take effect after restarting the game. Unknown or missing
languages fall back to English.

| Game language | Code | Server-list tag | Button |
|---|---|---|---|
| English | `en` | `[Blocked Player]` | `Profile` |
| French | `fr` | `[Joueur bloqué]` | `Profil` |
| German | `de` | `[Blockierter Spieler]` | `Profil` |
| Spanish (Spain) | `es` | `[Jugador bloqueado]` | `Perfil` |
| Spanish (Latin America) | `es-419` | `[Jugador bloqueado]` | `Perfil` |
| Polish | `pl` | `[Zablokowany gracz]` | `Profil` |
| Portuguese (Brazil) | `pt-br` | `[Jogador bloqueado]` | `Perfil` |
| Russian | `ru` | `[Заблокированный игрок]` | `Профиль` |
| Simplified Chinese | `zh-hans` | `[已屏蔽玩家]` | `主页` |
| Traditional Chinese | `zh-hant` | `[已封鎖玩家]` | `個人檔案` |
| Ukrainian | `uk` | `[Заблокований гравець]` | `Профіль` |
| Italian | `it` | `[Giocatore bloccato]` | `Profilo` |
| Japanese | `ja` | `[ブロックしたプレイヤー]` | `プロフィール` |
| Korean | `ko` | `[차단한 플레이어]` | `프로필` |
| Turkish | `tr` | `[Engellenen Oyuncu]` | `Profil` |
| Hungarian | `hu` | `[Letiltott játékos]` | `Profil` |
| Romanian | `ro` | `[Jucător blocat]` | `Profil` |

### Last-match window

| Code | Button | Title | Host | Level prefix | Scout / Engineer / Driller / Gunner |
|---|---|---|---|---|---|
| `en` | Last Match Players | Previous Match Players | Host | `Lv. ` | Scout / Engineer / Driller / Gunner |
| `fr` | Équipe précédente | Joueurs de la partie précédente | Hôte | `Niv. ` | Éclaireur / Ingénieur / Foreur / Tireur |
| `de` | Letztes Team | Spieler der letzten Runde | Host | `Stufe ` | Späher / Ingenieur / Bohrer / Schütze |
| `es` | Equipo anterior | Jugadores de la partida anterior | Anfitrión | `Niv. ` | Explorador / Ingeniero / Perforador / Artillero |
| `es-419` | Equipo anterior | Jugadores de la partida anterior | Anfitrión | `Niv. ` | Explorador / Ingeniero / Perforador / Artillero |
| `pl` | Poprzednia drużyna | Gracze z poprzedniej gry | Gospodarz | `Poz. ` | Zwiadowca / Inżynier / Wiertacz / Strzelec |
| `pt-br` | Equipe anterior | Jogadores da partida anterior | Anfitrião | `Nív. ` | Escoteiro / Engenheiro / Perfurador / Artilheiro |
| `ru` | Прошлая команда | Игроки прошлой игры | Хост | `Ур. ` | Разведчик / Инженер / Бурильщик / Стрелок |
| `zh-hans` | 上局玩家信息 | 上局玩家信息 | 房主 | `等级 ` | 侦察兵 / 工程师 / 钻机手 / 枪手 |
| `zh-hant` | 上局玩家資訊 | 上局玩家資訊 | 房主 | `等級 ` | 偵察兵 / 工程師 / 鑽機手 / 槍手 |
| `uk` | Минула команда | Гравці минулої гри | Хост | `Рів. ` | Розвідник / Інженер / Бурильник / Стрілець |
| `it` | Squadra precedente | Giocatori della partita precedente | Host | `Liv. ` | Esploratore / Ingegnere / Trivellatore / Artigliere |
| `ja` | 前回のチーム | 前回のプレイヤー | ホスト | `Lv. ` | スカウト / エンジニア / ドリラー / ガンナー |
| `ko` | 이전 팀 | 지난 게임 플레이어 | 호스트 | `Lv. ` | 스카우트 / 엔지니어 / 드릴러 / 거너 |
| `tr` | Önceki Takım | Önceki Maç Oyuncuları | Ev Sahibi | `Sv. ` | İzci / Mühendis / Delici / Nişancı |
| `hu` | Előző csapat | Előző játék játékosai | Házigazda | `Szint ` | Felderítő / Mérnök / Fúró / Lövész |
| `ro` | Echipa anterioară | Jucătorii meciului anterior | Gazdă | `Niv. ` | Cercetaș / Inginer / Forator / Pușcaș |

## Adding or correcting a translation

1. Add a branch in `ui_strings()` in `src/ui_strings.cpp` and keep all fields of `UiStrings` filled.
2. Add the row to this table.
3. Use escaped wide-string literals (`L"\uXXXX"`) for non-ASCII characters,
   matching the existing style. This keeps the source independent of the
   compiler's source encoding.
4. Keep the brackets in the tag string itself; the mod inserts the string as-is.

The button width defaults to `50`. For long labels, set `width=0` in
`data/profile_button.txt` to let the button size itself from the text.
