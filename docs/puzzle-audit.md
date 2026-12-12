# Audit degli enigmi di Black Dahlia

Audit del 12 dicembre 2026 sui dati italiani installati e sul motore a partire da `db1cf73`. Il censimento dei 122 script AGES ha trovato 242 chiamate al comando `0x1a`, con 48 identificatori distinti. Le directory `PUZZLE/Pn` contengono 35 identificatori distinti. Il conteggio comprende interazioni come il cassetto iniziale e la lente P70, oltre agli enigmi con esito.

```powershell
python tools/census-ages.py "GAME_DATA/BDAHLIA/SCRIPT" --commands
```

Il controllo ha incrociato le chiamate AGES con gli accessi dall'inventario, le risorse e i gestori in `ages.cpp` e `metaengine.cpp`. La tabella riporta le prove più pertinenti. **Mouse** indica una prova Windows documentata con input reale. **Diagnostica** indica input iniettato, stato predisposto o un controllo interno. **Continuità** indica una prova sulla catena di salvataggi partita dall'apertura. Per i risultati già registrati si rimanda a [PROGRESS.md](../PROGRESS.md). Il superamento di un percorso in continuità copre gli enigmi attraversati da quel percorso.

## Enigmi e interazioni numerate

| ID | Interazione | Verifica dello sviluppo e lacune |
| --- | --- | --- |
| P0 | Foglio e revolver nel cassetto | Modi 16 e 189 per spostamento, ritaglio, prelievo ed esito 100. Continuità 120/123. |
| P2 | Sacco e gemma di rune | Modi 74/75 per inserimenti, soluzione e persistenza. Mouse con `--rune-solution` per i 24 tasselli. Continuità 158 fino a E14. Resta il confronto dell'illuminazione con l'originale. |
| P7 | Valigia di Ernie | Modo 25 per fogli, fotografia e riapertura. Continuità 125/126. Confronto delle sovrapposizioni e del trascinamento aperto. |
| P8 | Vetrata al tavolo luminoso | Modo 22 per entrambe le viste, spostamento, maschere e preset originale, modo 20 per la persistenza. Continuità 123. Le chiamate AGES indicano la modalità della vista. La prova del preset copre la disposizione finale, la composizione integrale per trascinamento resta da collaudare. |
| P9 | Incontro a tempo in C10B | Modi 29, 129, 134 e 135 per vittoria, timeout e colpi esauriti; 213 per sconfitta diretta da N1. Continuità 128. Verificare il recupero del salvataggio dopo la sconfitta diretta nella partita normale. |
| P11 | Cassaforte di Winslow | Modo 40 per apertura, fascicolo e lasciapassare; continuità 133 fino a C12B. Resta il confronto visivo completo. |
| P14 | Cassetta di legno dell'inventario | Modo 178 per controlli mascherati, chiusura e raccolte separate. Modi 34 e 39 per l'uso dei due oggetti; continuità 132. Restano cadenza e suoni della ruota. |
| P15 | Serratura della cassettiera di Louie | Modi 33 e 34 per rifiuto, apertura e dente. Mouse con `--dresser-key`, incluso l'annullamento. Continuità 132. |
| P20 | Pacchetto di nove BBM | Risorse B0–B8 in `P2C/PUZZLE/P20/PUZZLE.PL`. Nessun comando 20 nel corpus AEX e nessun percorso identificato nell'audit. L'uso originale e l'eventuale accesso nativo restano da accertare. |
| P21 | Tavola e cassetti del museo | Modi 49 e 197 per reset, sequenza, accesso all'inventario e prosecuzione. Continuità 137 fino a C30A. |
| P22 | Sigillo | Modo 44 e continuità 136 per soluzione e trasferimento C24B → C22B. Resta il confronto visivo. |
| P26 | Piegatura dell'invito | Mouse con `--invitation-save` per soluzione, annullamento, pieghe ampie e riapertura; modo 20 per persistenza. Resta il confronto delle collisioni fra lembi. L'ID P26 si riferisce qui al pacchetto dell'invito. |
| P27 | Porta dei simboli nel sogno | Modi 55 e 57 per scambi, animazione, suoni e uscita. Continuità 138 fino a D04A. |
| P29 | Nove imposte di Santini | Modi 142 e 144 per tutte le imposte e la prosecuzione. Mouse con `--window-shutter` per trascinamento parziale e rilascio risolutivo. Continuità 145. |
| P32 | Valvole e manometri | Modi 146–148 per limiti, soluzione e uscita a C37B. Mouse con `--pipe-valves`. Continuità 152. |
| P34 | Leve e sbarre | Modi 149–150 per la soluzione. Mouse con `--antechamber-bars`. Continuità 152 fino a C39B. |
| P35 | Pannelli della porta del corvo | Modo 56 per reset e trasferimento. Mouse con `--tower-panels` per tutti i pannelli, annullamento e soluzione. Continuità 141. Le due copie del pacchetto coincidono. |
| P36 | Candelabri | Modo 59 per il percorso e l'oggetto 131. Mouse con `--candle-pins` per le due direzioni di rotazione e la soluzione. Continuità 154. |
| P38 | Anelli dei pianeti in E02 | Modo 63 per voce, dettaglio, soluzione e trasferimento. Continuità 157. Distinto dalle camminate planetarie di D03A. |
| P39 | Prima porta del tesoro | Modi 64–66 per le sbarre, l'uscita e la progressione. Continuità 157. Resta il confronto visivo del meccanismo. |
| P40 | Chiavi della seconda porta | Modo 65 per compatibilità e combinazione. Mouse con `--treasure-keys` per inserimento, rotazione ed estrazione. Continuità 157. |
| P41 | Ingranaggio della terza porta | Modo 66 per errori, otto avanzamenti e passaggio a E05. Continuità 157. Resta il confronto visivo. |
| P42 | Argano e trappola | Modi 68–70 per indizio, manovra, sconfitta e fuga. Continuità 157 fino a E07. La sequenza completa dal salvataggio con mouse reale resta aperta. |
| P44 | Quattro facce dei cilindri | Modi 72/73 per soluzione e ripristino; 209 per rilascio finale e filmato completo. Continuità 158 fino a E13. Resta il confronto visivo. |
| P46 | Blocchi scorrevoli del sarcofago di E09 | Mouse con `--slider-solution` per 63 spostamenti, collisione, animazione, audio e filmato integrale. Modo 195 per il ramo del codice. Restano confronto diretto con l'originale e ruolo dei BBM P46_H. |
| P47 | Pezzi di pietra e vasca | Modi 186–188 per raccolta, puzzle e uscita. Mouse con `--crypt-object rocks` per soluzione dopo riapertura. Modo 20 per persistenza. Restano confronto visivo e integrazione della diramazione nella prova continua. |
| P52 | Vassoio del baule di Collins | Modi 77 e 79 per copertura delle lettere, prelievo e prosecuzione. Continuità 159. Resta il confronto del trascinamento nativo. |
| P59 | Cassa di Winslow sul treno | Modi 92 e 211 per soluzione, foro frontale e recupero dei pezzi. Mouse da copia di un salvataggio reale con `--winslow-crate-save`. Continuità 163 fino a Los Angeles. Restano combinazioni alternative. |
| P67 | Anelli del bastone di Wellington | Modo 107 per soluzione, mappa e persistenza; 196 per il ramo del codice. Continuità 170. |
| P68 | Ricomposizione dei telegrammi | Modo 119 per scorrimento, spostamento, ripristino e apertura dei due telegrammi. Continuità 170. La prova dispone i frammenti, verifica l'errore oltre tolleranza e ripristina la posizione valida. La soluzione interamente manuale col mouse resta aperta. |
| P70 | Lente sulla mappa a parete | Comando 70 in L17, senza esito risolutivo proprio. Modo 108 per uso ripetuto, composizione e ritaglio. |
| P73 | Quadranti e oculare del telescopio | Modi 109/110 per coordinate, persistenza e bersaglio di storia; 208 per i filmati nascosti. Continuità 171. Restano il confronto dei quadranti, il trascinamento e gli altri tre bersagli. |
| P76 | Orologio a cucù | Modo 113 per le lancette, il flag 251 e l'uscita. Continuità 171. Resta il trascinamento reale su desktop. |
| P77 | Esiti del finale | Modi 114–118 per esiti e scadenza. Continuità 172 fino al finale vincente. Mouse con `--finale-save` fino al menu. Restano il confronto di tempi e aree degli esiti di sconfitta. |
| P78 | Solitario triangolare di Santini | **Mancante.** C33A a `0x17d0` apre `c33z3` a `0x1d40`. Il suo hotspot a `0x1d71` invoca 78 a `0x1d8a`. Il PE italiano instrada da `0x407a65` a `0x435490` e apre il pacchetto di 36 risorse. `ages.cpp` non gestisce il comando 78. Lo script ripristina il dettaglio dopo la chiamata e il gestore AGES non legge un flag di vittoria. |

## Interazioni di storia senza un ID di pacchetto dedicato

| Interazione | Prove rilevanti e copertura |
| --- | --- |
| Cassetti, schedario e documenti dell'ufficio | 12, 16, 17, 46 e continuità 120/123. Restano il confronto visivo delle pagine e altre interazioni dei cassetti. |
| Telefoni e risposte testuali | 18, 23, 36, 81, 89 e mouse nei modi 166/167. Le risposte alternative e il confronto nelle altre localizzazioni restano aperti. |
| Fotografia, discorsi che sbloccano luoghi e oggetti da presentare | 25–27 e continuità 125–128. Altri rami di colloquio restano in TODO. |
| Disco e apparecchio di C22C | 48 e continuità 137. |
| D03A e vasca D04A | 57, 60, 61, continuità 138/140. Il ritorno e il ramo dei pianeti sono coperti, il confronto visivo resta aperto. |
| Labirinto C35B, torcia e percorsi E07 | 68, 70, 71, 148, 155/156 e continuità 152/157–158 per i percorsi principali. Restano diramazioni della cripta e interruttori. |
| Manufatto E08, inserimenti E13 | 74, 186 e mouse con `--crypt-object artifact`; continuità 158 per gli inserti e il pugnale. |
| Valigia, spago, registro e porte del treno | 81–87 e continuità 159–163. Restano altre risposte e la verifica delle porte nelle altre carrozze. |
| Pacco di Los Angeles, ricerca negli archivi e armadietto 37 | 91/212 per espresso e standard, 94 per archivio, 103 per armadietto. Continuità 164 e 169. Resta lo standard da una partita normale. |
| Incendio e fuga dalla casa | 111/112 per tempo, sconfitta e fuga; continuità 171 per salvataggio e prosecuzione. Restano combinazioni degli armadietti e interazioni col mouse. |

## Priorità emerse

1. Implementare P78 dal dettaglio di C33A, con regole, maschere, audio, uscita e ripristino della vista. Collaudare il percorso dal salvataggio precedente a C33A.
2. Identificare l'eventuale chiamante di P20 nel PE italiano prima di attribuirgli un enigma mancante.
3. Eseguire soluzioni col mouse per P8, P68 e P76 e il ramo completo di P42. Ripetere le prove in una partita continua dove mancano.
4. Verificare finestre di salvataggio, ripristino, errori e resa originale per ciascun enigma. La copertura attuale varia per interazione e per edizione.

## Regressioni rieseguite

La build Windows separata conteneva il codice di gioco di `db1cf73` e la diagnostica locale 214. L'audit ha rieseguito il rilevamento, l'avvio da salvataggio e 21 modi. Gli altri esiti in tabella provengono dai collaudi già registrati.

| Modi superati | Cartella dei log in `%TEMP%` |
| --- | --- |
| 7, 20, 22, 75, 119 | `blackdahlia-tests-1ebd24cfc29249d59962fb1545d993d2` |
| 142, 146, 149, 194 | `blackdahlia-tests-22f97e0fad8b47c1a20b5dd8e45d5fff` |
| 65, 79, 92, 107 | `blackdahlia-tests-551a249f670b428f8eebe84b0e6ee848` |
| 16, 178, 34, 39 | `blackdahlia-tests-4be671d5339c4fde92f3fad088a45d37` |
| 55, 72, 108, 109 | `blackdahlia-tests-87fb8053fb3d44dda6fe807839b255b7` |
