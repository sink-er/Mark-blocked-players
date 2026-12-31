# UI translations

MBPId localizes the server-list tag, the profile button, the ESC last-match window, the update notice, and the debug failure notice:

- the server-list tag appended after the region: `[Blocked Player]`
- the profile button in the ESC player list: `Profile`
- the ESC top-bar entry and popup title: `Previous Match Players`
- the popup's host tag, level prefix, and four role names
- the chat update notice: latest version, current version, and release page URL
- the optional chat failure notice (only with `data/update_debug.txt`): `{error}` technical summary, for example `HTTP 403`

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

### Update notice

The update notice is sent once per successful check through the normal chat
channel. `{latest}` is the validated GitHub release version (for example
`v0.4.0`), `{current}` is the compiled mod version (for example `v0.3.0`), and
`{url}` is the fixed page
`https://github.com/sink-er/Mark-blocked-players/releases/latest`. Remote
release notes are never displayed.

| Code | Template |
|---|---|
| `en` | MBPId update available: {latest} (current {current}). Download it manually from {url}. |
| `fr` | Mise à jour de MBPId disponible : {latest} (actuelle {current}). Téléchargez-la manuellement depuis {url}. |
| `de` | MBPId-Update verfügbar: {latest} (aktuell {current}). Bitte manuell herunterladen: {url}. |
| `es` | Actualización de MBPId disponible: {latest} (actual {current}). Descárgala manualmente desde {url}. |
| `es-419` | Actualización de MBPId disponible: {latest} (actual {current}). Descárgala manualmente desde {url}. |
| `pl` | Dostępna jest aktualizacja MBPId: {latest} (obecna {current}). Pobierz ją ręcznie ze strony {url}. |
| `pt-br` | Atualização do MBPId disponível: {latest} (atual {current}). Baixe manualmente em {url}. |
| `ru` | Доступно обновление MBPId: {latest} (текущая {current}). Скачайте вручную: {url}. |
| `zh-hans` | MBPId 发现新版本 {latest}（当前 {current}），请前往 {url} 手动更新。 |
| `zh-hant` | MBPId 發現新版本 {latest}（目前 {current}），請前往 {url} 手動更新。 |
| `uk` | Доступне оновлення MBPId: {latest} (поточна {current}). Завантажте вручну: {url}. |
| `it` | Aggiornamento MBPId disponibile: {latest} (attuale {current}). Scaricalo manualmente da {url}. |
| `ja` | MBPId の新しいバージョン {latest} が利用可能です（現在 {current}）。{url} から手動で更新してください。 |
| `ko` | MBPId 새 버전 {latest}이(가) 사용 가능합니다(현재 {current}). {url}에서 수동으로 업데이트하세요. |
| `tr` | MBPId güncellemesi mevcut: {latest} (mevcut {current}). {url} adresinden el ile indirin. |
| `hu` | Elérhető a MBPId frissítése: {latest} (jelenlegi {current}). Töltse le manuálisan innen: {url}. |
| `ro` | Actualizare MBPId disponibilă: {latest} (actuală {current}). Descărcați-o manual de la {url}. |

### Debug failure notice

Only shown when `data/update_debug.txt` exists, once after the final failed
attempt. Regular installations keep the chat silent on failure.

| Code | Template |
|---|---|
| `en` | MBPId update check failed: {error}. Retry stopped; see UE4SS.log for details. |
| `fr` | Échec de la vérification de mise à jour de MBPId : {error}. Nouvelle tentative arrêtée ; voir UE4SS.log pour plus de détails. |
| `de` | MBPId-Updateprüfung fehlgeschlagen: {error}. Keine weiteren Versuche; siehe UE4SS.log für Details. |
| `es` | Error al comprobar actualizaciones de MBPId: {error}. Se detuvieron los reintentos; consulta UE4SS.log para más detalles. |
| `es-419` | Error al comprobar actualizaciones de MBPId: {error}. Se detuvieron los reintentos; consulta UE4SS.log para más detalles. |
| `pl` | Nie udało się sprawdzić aktualizacji MBPId: {error}. Zaprzestano ponawiania; szczegóły w UE4SS.log. |
| `pt-br` | Falha na verificação de atualização do MBPId: {error}. Novas tentativas interrompidas; veja UE4SS.log para detalhes. |
| `ru` | Ошибка проверки обновлений MBPId: {error}. Повторы остановлены; подробности — в UE4SS.log. |
| `zh-hans` | MBPId 更新检查失败：{error}（已停止重试，详情见 UE4SS.log） |
| `zh-hant` | MBPId 更新檢查失敗：{error}（已停止重試，詳情見 UE4SS.log） |
| `uk` | Помилка перевірки оновлень MBPId: {error}. Повтори зупинено; подробиці — в UE4SS.log. |
| `it` | Verifica degli aggiornamenti di MBPId non riuscita: {error}. Nuovi tentativi interrotti; vedi UE4SS.log per i dettagli. |
| `ja` | MBPId の更新チェックに失敗しました：{error}（再試行を停止しました。詳細は UE4SS.log を確認してください） |
| `ko` | MBPId 업데이트 확인 실패: {error} (재시도를 중단했습니다. 자세한 내용은 UE4SS.log를 확인하세요) |
| `tr` | MBPId güncelleme denetimi başarısız: {error}. Yeniden denemeler durduruldu; ayrıntılar için UE4SS.log dosyasına bakın. |
| `hu` | A MBPId frissítésének ellenőrzése sikertelen: {error}. Az újrapróbálkozások leálltak; részletek: UE4SS.log. |
| `ro` | Verificarea actualizărilor MBPId a eșuat: {error}. Reîncercările au fost oprite; consultați UE4SS.log pentru detalii. |

## Adding or correcting a translation

1. Add a branch in `ui_strings()` in `src/ui_strings.cpp` and keep all fields of `UiStrings` filled.
2. Add the row to this table.
3. Use escaped wide-string literals (`L"\uXXXX"`) for non-ASCII characters,
   matching the existing style. This keeps the source independent of the
   compiler's source encoding.
4. Keep the brackets in the tag string itself; the mod inserts the string as-is.

The button width defaults to `50`. For long labels, set `width=0` in
`data/profile_button.txt` to let the button size itself from the text.
