# Motore Black Dahlia

- Lavora in `engines/blackdahlia` e compila il motore in un albero ScummVM separato. Leggi l'ultima sezione di ripresa in `PROGRESS.md` e le attività aperte in `TODO.md`.
- Usa i dati originali come input in sola lettura. Conserva nel repository codice, note tecniche e strumenti riproducibili. Escludi eseguibili del gioco, risorse, dump integrali e credenziali dai commit.
- Ricava le semantiche AGES dagli script e dall'eseguibile originale. Registra gli indirizzi, la variante analizzata, la copertura del collaudo e ciò che resta da verificare. Mantieni accessibili le viste diagnostiche mentre entra in funzione la progressione reale.
- Compila e verifica il rilevamento e i test diagnostici rilevanti prima di pubblicare un checkpoint. Aggiorna `PROGRESS.md` e `TODO.md`, crea commit descrittivi e confronta `HEAD` con `git ls-remote origin refs/heads/main` dopo il push. Evita il force push.
- Per le regressioni Windows usa `tools/test-engine.ps1` con la build separata e i dati originali. Seleziona con `-Modes` le prove rilevanti: `7` per AGES, `9` per l'apertura completa, `12` per i documenti, `13` per la prima mappa, `14` per l'arrivo e le camminate di C06A, `15` per i dialoghi di C06A, `16` per il flag del cassetto e il pacchetto P0, `17` per l'album e il flag 102, `18` per il telefono e JP102PH, `19` per CD1B e la seconda mappa, `20` per salvataggio e ripristino. Per la prova 15 usa un timeout di almeno 300 secondi. Conserva i log e i salvataggi di prova fuori dal repository; non terminare una prova ancora in riproduzione solo perché non produce nuovi messaggi.
- Considera il gioco completo dopo una verifica dall'avvio originale al finale, con tutti i capitoli e gli enigmi giocabili, le condizioni di fine partita e i salvataggi verificati.
- Controlla la quota Codex nei checkpoint, quando è accessibile. Prepara la ripresa al 5% residuo e conserva le risorse finali per collaudo, documentazione, commit e verifica del push prima di fermare le nuove funzionalità all'1%.
- Per C09B, il modo 21 copre i documenti, gli oggetti usati con Helen, il dialogo sbloccato dai trasferimenti di WMAP2, le sei pagine del libro e il percorso al tavolo. Usa un timeout di almeno 690 secondi.
- Il modo 22 verifica le due modalità del tavolo P8, lo spostamento di un frammento, la sovrapposizione delle 30 maschere rosse e il preset originale caricato da P8.INI. Abbinalo al modo 20 per verificare la persistenza. Usa un timeout di almeno 65 secondi.
- Il modo 23 verifica l'arrivo a C06B, il percorso da N2 a N6, le risposte del telefono e lo sblocco di C07B. Usa un timeout di almeno 150 secondi. Esegui anche il modo 18 dopo modifiche al telefono.
- Il modo 24 verifica l'arrivo a C07B, il prelievo del santino, le due facce nell'inventario e lo sblocco di C08B. Usa un timeout di almeno 100 secondi.
- Il modo 25 verifica il dialogo di Ernie, il recupero della fotografia dalla valigia P7 e il ritorno a Louie in C07N2. Usa un timeout di 600 secondi.
- Il modo 26 verifica l'identificazione della fotografia con Merylo e il conseguente ramo dello script di Louie. Usa un timeout di almeno 120 secondi.
- Il modo 27 verifica il rifiuto di Louie, la possibilità di riprovare con la fotografia e il trasferimento a C10B con i filmati originali. Usa un timeout di almeno 340 secondi.
- Dopo modifiche ai panorami esegui i modi 8, 9, 10 e 20 per la proiezione, l'inquadratura iniziale, le aree interattive e il ripristino della camera. Per il modo 9 usa 600 secondi per includere tutti i filmati dell'apertura.
- Il modo 28 verifica due cicli dello stesso panorama animato. Eseguilo dopo modifiche alla riproduzione Smacker dei panorami.
- Il modo 29 verifica la sconfitta a tempo in N3B, un colpo valido nella maschera P9 di N2B e l'ingresso in C12A attraverso CD2A. Usa un timeout di almeno 320 secondi.
- Il modo 213 verifica il percorso di sconfitta diretta dal panorama C10B/N1. Il clic passa per l'area originale e deve riprodurre tutti i fotogrammi di C10W14 e JP110E5. Usa almeno 160 secondi.
- Il modo 129 parte dal panorama C10B/N1, mira alla valvola come si vede nel filmato di N2 e usa la maschera in N2B fino a C12A. Esegui i modi 29 e 129 dopo modifiche alle aree interattive o al finale dell'incontro. Usa almeno 320 secondi.
- Il modo 134 verifica la sconfitta dopo sei colpi mancati in N2. Il modo 135 segue N1, mira alla bottiglia in N3 e usa la maschera in N3B fino a C12A. Dopo modifiche alle coordinate degli hotspot di C10B esegui entrambi. Per il modo 135 usa almeno 320 secondi.
- Il modo 30 verifica le varianti 3 e 4 di WMAP con le risorse WMAP2. Abbinalo ai modi 13 e 19 dopo cambiamenti alla mappa. Usa almeno 360 secondi per includere i filmati del modo 13.
- Il modo 31 verifica l'ingresso di CD2A, il dialogo di C12A/N0 e il primo panorama di C12A. Usa un timeout di almeno 500 secondi.

- I modi 33 e 34 verificano P15 e la raccolta del dente. Il modo 34 recupera prima la cassetta e la chiave attraverso l'inventario. Usa almeno 160 secondi.
- Il modo 191 riproduce una chiave bloccata dopo un tentativo interrotto. Su Windows usa `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --dresser-key` per annullare, riusare la chiave dalla barra di gioco e prendere il dente.

- Il modo 32 verifica C13A, la visita a C16A, le ceneri, il taccuino, il ripristino di BDMUS02 dopo CIN2D1B e lo sblocco di C15A. Usa un timeout di 600 secondi.

- Il modo 35 verifica l'arrivo a C15A, DW215IA, DW215PC e il trasferimento CD2B fino a C15B/N2. Usa un timeout di almeno 340 secondi.

- Il modo 37 verifica C18A, la statuetta nel carretto e il passaggio a C19A. Usa almeno 230 secondi. Passa il `blackdahlia.076` generato dal modo 37 a `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --bellhop-door-save` per verificare il clic sul sopraluce dal normale avvio con salvataggio.

- Il modo 38 verifica la camminata e le tre visite al vaso in C19A. Usa almeno 310 secondi.

- Il modo 39 verifica entrambe le chiavi nella cassetta, l'apertura dell'armadio di C19A e i lati dell'invito. Abbinalo al modo 34 dopo modifiche alla cassetta.

- Il modo 36 verifica il fiammifero, la telefonata di C17A e l'arrivo a C18A. Usa almeno 500 secondi e abbinalo ai modi 18 e 23 dopo modifiche al telefono.

- Il modo 40 verifica la cassaforte P11, il fascicolo, il lasciapassare e il passaggio a C12B. Usa almeno 125 secondi. Dopo modifiche al runtime dei documenti esegui anche i modi 34 e 39.

- Il modo 41 verifica i dialoghi aggiuntivi di C13A e C15A e il trasferimento a CD2B con gli esiti delle indagini predisposti. Usa almeno 590 secondi.

- Il modo 42 verifica la mappa da C12B, l'arrivo a C21B e i due primi colloqui. Usa almeno 460 secondi. Il modo 43 verifica l'invito a C26B, il ritorno a C21B e la selezione di C24B. Usa almeno 630 secondi.

- Il modo 44 verifica il sigillo P22 e il trasferimento C24B → C22B. Usa almeno 160 secondi.

- Il modo 45 verifica la piuma di C12B e il trasferimento C22B → CD2C → C22C. Usa almeno 320 secondi.

- Il modo 46 verifica la selezione con il mouse della querela di Finster nel dialogo di Merylo e lo sblocco dell'album. Usa almeno 150 secondi. Dopo modifiche alla selezione dei dialoghi esegui anche i modi 12 e 26.

- Il modo 47 verifica le attese degli eventi ACTIVE di C26A e C22B, la voce e la disponibilità della mappa.

- Il modo 48 verifica le camminate di C22C, la raccolta del disco, il suo uso dall'inventario, JP222C e l'ingresso nel museo con la torcia. Usa almeno 190 secondi.

- Il modo 50 verifica le mappe di CD3, le destinazioni abilitate e il ritorno dai sogni via exit_dreams. Dopo modifiche alla mappa esegui anche i modi 13, 19 e 30.

- Il modo 49 verifica l'ordine dei cassetti P21, il reset, la cartolina di CD3A e il primo panorama di C30A. Usa almeno 590 secondi.
- Il modo 197 verifica l'inventario di P21 dalla vista della tavola e dal dettaglio centrale, con la scorciatoia e la barra originale. Abbinalo ai modi 49 e 194 dopo modifiche ai comandi di P21.

- Il modo 51 collauda il libro di astrologia di C30A e il taccuino. Il modo 52 collauda l'arrivo a C29A dalla mappa, due argomenti con Sullivan e lo sblocco di C31A. Usa almeno 320 secondi per il modo 52.

- Il modo 58 verifica le tre camminate di C41A e gli undici dettagli. Abbinalo ai modi 34 e 39 dopo modifiche alla gestione dei dettagli.

- Il modo 57 parte dal colloquio di Cassandra, verifica P27 dentro D02A, segue il primo collegamento di D03A e usa l'uscita per tornare a C30A. Usa un timeout di almeno 310 secondi e abbinalo al modo 55 dopo modifiche a P27.

- Il modo 59 predispone CIN339B2, verifica il percorso di C41B da N1 ai candelabri, risolve P36 e controlla la raccolta dell'oggetto 131. Abbinalo ai modi 58, 34 e 39 dopo modifiche ai dettagli e usa almeno 340 secondi. Il modo interattivo 205 si collauda con `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --candle-pins`, che verifica il fondo originale, le due direzioni di rotazione, gli indicatori e la soluzione col mouse.

- Il modo 60 verifica la sequenza dei pianeti di D03A fino al panorama iniziale di D04A. Abbinalo al modo 57 per controllare anche la porta e l'uscita verso Cassandra.

- Il modo 61 verifica la vasca in D04A, il ritorno con Esc, il secondo colloquio con Cassandra e la visione di D04B fino a C41B/N4. Il loop D04WATER deve rimanere attivo nella vasca e fermarsi prima dei filmati di ritorno. Predispone l'oggetto 131, ottenibile con la prova 59. Usa almeno 500 secondi.

- Il modo 62 verifica il colloquio in C41B/N4, la camminata verso N5, l'evento differito e il passaggio a E02 tramite CD4. Usa almeno 590 secondi e abbinalo al modo 47 dopo modifiche agli eventi ACTIVE.

- Il modo 63 verifica l'ingresso in E02, la voce 326, il dettaglio e la soluzione di P38 attraverso il secondo hotspot. Usa almeno 590 secondi fino a E03. Abbinalo ai modi 34 e 39 dopo modifiche ai dettagli statici.

- Il modo 64 verifica la prima porta di E03, le otto sbarre di P39 e il ritorno dal dettaglio. Abbinalo ai modi 34 e 39 dopo modifiche ai dettagli presentati sopra un filmato.

- Il modo 8 verifica anche il trascinamento verticale, l'accesso alla prima e all'ultima riga della sorgente, le aree interattive ai due limiti e l'animazione del puntatore AGES.

- Il modo 54 collauda l'arrivo a C31A, le 19 schede del fascicolo, i due colloqui, il medaglione e la destinazione C40 sulla mappa. Usa almeno 340 secondi. Dopo modifiche alla gestione dei dettagli esegui anche i modi 34 e 39.
- Il modo 203 apre l'indice di C31A per `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --santini-report`. La prova verifica il puntatore, il colloquio, tutte e tre le pagine, la priorità dell'indizio sul bordo per sfogliare, il ritorno all'indice e i due flag della mappa.

- Il modo 55 verifica P27, la combinazione della porta, i 30 fotogrammi del simbolo sollevato e i suoni di rotazione e rilascio. Abbinalo al modo 20 per la persistenza e al modo 29 dopo modifiche ai cursori personalizzati.

- Il modo 56 collauda la mappa della torre C40, il secondo hotspot che richiama P35, il reset della sequenza e il trasferimento a C41A. Dopo modifiche alla mappa abbinalo ai modi 13, 19, 30 e 50. Per l'input di P35 usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --tower-panels`. Il modo interattivo 202 controlla i sei pannelli al passaggio, alla pressione e al rilascio, l'annullamento trascinando fuori e la soluzione col mouse.

- Il modo 65 verifica P39 e P40 in sequenza, incluse le chiavi incompatibili, la combinazione e il ritorno dal tesoro. Il modo interattivo 206 si collauda con `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --treasure-keys`. Verifica estrazione, reinserimento, rotazione e soluzione col mouse. Dopo modifiche ai dettagli abbina i modi 34 e 39.

- Il modo 66 collauda le tre porte di E03, gli otto avanzamenti di P41 e il trasferimento a E05. Verifica anche che il primo piano della terza porta non ricompaia dopo i filmati. Dopo modifiche alla gestione dei dettagli abbinalo ai modi 7, 34 e 39, con timeout di 590 secondi.

- Il modo 67 apre il fascicolo di Finster per una prova manuale. Controlla che il puntatore segua il mouse anche nei dettagli e al ritorno. Nel rapporto verifica le due etichette originali di Finster e del detective e la loro scomparsa all'uscita dall'area. Per la regressione automatica del fascicolo esegui il modo 12.
- I modi 180, 181 e 182 aprono, rispettivamente, il corridoio degli armadietti, il panorama di Cassandra e una porta già visitata di E11. Sul desktop usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --scene-labels lockers`. Sostituisci `lockers` con `cassandra` o `temple` per gli altri due casi. La prova degli armadietti verifica anche il riquadro a schermo, la sua scomparsa durante la rotazione e la ricomparsa al ritorno dal dettaglio.

- Il modo 68 entra in E05, verifica che il passaggio da N1 a N4 sia nascosto prima dell'indizio, controlla la torcia e l'attesa in N3, quindi apre N4, aziona P42 e raggiunge N1B. Dopo modifiche alla torcia abbinalo al modo 48. Dopo modifiche al ripristino abbinalo al modo 20.

- Il modo 69 verifica il ramo della trappola di E05 e la fine della partita. Il modo 70 disattiva il comando destro dell'argano, verifica l'ingresso in E07 con torcia e bussola e mostra il primo panorama. Usa almeno 300 secondi per includere i filmati. Dopo modifiche alla persistenza esegui anche il modo 20.

- Il modo 71 attraversa E07 fino a N19 con gli eventi del mouse, salva e ripristina la bussola e verifica il trasferimento verso la terza porta di E11. Dopo modifiche alla risoluzione delle camminate abbinalo ai modi 7, 8, 9, 10, 20 e 73.
- Dopo modifiche alla bussola, esegui i modi 204, 70, 71 e 148. Il 204 confronta il riquadro da 89×89 con la risorsa originale alle quattro direzioni cardinali e al passaggio per lo zero. Usa `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --compass-save SAVE_063` per aprire i corridoi di C35B da un salvataggio normale. Ripeti con il salvataggio .059 per E07.

- Il modo 72 collauda le quattro facce dei cilindri P44 e il flag 243. Il modo 73 parte da E07, apre i quattro hotspot di E11/N2, verifica il ripristino intermedio e raggiunge E13. Usa almeno 320 secondi e abbina il modo 20 dopo modifiche alla persistenza.

- Il modo 75 verifica le texture MCG, lo stato incompleto e la soluzione di P2 con una rotazione diversa da zero. Il modo 74 parte da E13, verifica l’uso del sacco prima e dopo P2, salva le posizioni, allinea i tre inserti e prende il pugnale. Usa almeno 420 secondi e abbina il modo 20 dopo modifiche alla persistenza.

- Il modo 76 verifica le due risposte di E14 e l’ingresso in E16. Usa almeno 790 secondi per includere CIN414B e CIN416A. Il modo 77 copre Jennings, P52, le lettere e l’ingresso nel treno. Usa almeno 400 secondi. Il modo 79 verifica il solo baule, col vassoio che copre e poi scopre le lettere. Abbina 34 e 39 dopo cambiamenti ai dettagli.
- Il modo 78 verifica il posacenere, la pianta dei posti e il primo vagone. Usa almeno 260 secondi. Il modo 80 attraversa i sei vagoni da T04A a T04F e verifica l’ingresso in T03/N1.
- Il modo 81 verifica la pianta di T03, i blocchi iniziali del vagone bagagli e la risposta digitata al conduttore. Predispone JP5T1E, riprodotto dal modo 78. Il modo 82 prende lo spago, lega la valigia, salva e ripristina il timer e arriva in T02/N3. Il modo 83 verifica la caduta, il nuovo tentativo e la sconfitta. Usa almeno 160 secondi per ciascuna prova. Abbina il modo 20 dopo modifiche al salvataggio e i modi 18 e 23 dopo modifiche alla risposta digitata.
- Il modo 84 verifica il ritorno nell'ufficio vuoto del conduttore, la scrivania, l'animazione del cassetto, le tre pagine del registro, il flag di scena e l'uscita nel corridoio. Abbinalo ai modi 34 e 39 dopo modifiche ai dettagli.
- Il modo 85 verifica la porta della cabina di Winslow, entrambi i fogli di T05 e il ritorno a T04D/N2. Usa almeno 320 secondi per includere CIN5T5A. Il modo 86 verifica i tre avvisi e la sconfitta al quarto tentativo di aprire la porta sbagliata. Usa almeno 170 secondi.
- Il modo 87 verifica il secondo colloquio col conduttore e la lista dei bagagli. Il modo 88 predispone il risultato di P59 e verifica Alice, CD5B e l'arrivo a L01. Usa almeno 590 secondi per il modo 88.
- Il modo 89 verifica il telefono di L01, il colloquio con la polizia e il ramo ABC Trasporti con l'indizio di L02 predisposto. Usa almeno 230 secondi. Il modo 90 verifica le mappe del treno e di Los Angeles. Dopo modifiche alla mappa abbinalo ai modi 13, 19, 30 e 50.

- Il modo 91 verifica la raccolta del pacco di L02, la spedizione espresso, il rifiuto anticipato della ricevuta, l’avanzamento della consegna sulla mappa e il registro in ricezione. Usa almeno 760 secondi.
- Il modo 212 segue la spedizione standard di L02. Verifica la risposta anticipata RC5L2IC1, gli avanzamenti 363 e 364 di WMAP11 prima della consegna 365 e la consultazione del registro in ricezione. Abbinalo al modo 91 dopo modifiche alla spedizione. Usa almeno 760 secondi.
- Il modo 92 verifica le tre viste di P59, i 19 clic della soluzione, JP5T3E e la disattivazione della cassa. Usa almeno 160 secondi. Il modo 93 riparte dalla cassa e continua con Alice, CD5B e L01. Usa almeno 630 secondi.

- Il modo 94 verifica scrivania, promemoria, quindici ricerche nei cassetti, aiuto, fascicolo e sblocco di L04. Usa almeno 310 secondi.
- Il modo 95 verifica L04, il ritorno all'albergo, entrambi gli argomenti di Maxwell in L05 e il rientro. Il modo 96 verifica Underhill, guardaroba, cassettiera, lettera e tovagliolo. Usa almeno 590 secondi.
- Il modo 97 verifica l'uso delle lettere con Ike in L07, il rientro dopo i due colloqui di polizia e il trasferimento a L08 attraverso CD6A. Usa almeno 760 secondi.
- I modi 98 e 99 verificano la mappa del CD6, i viaggi di WMAP12 e il ritiro del lasciapassare a L08/N1. Dopo cambiamenti alla mappa esegui anche i modi 13, 19, 30 e 50.

- Il modo 100 predispone JP612B, verifica il menu ACTIVE di Maxwell in L08/N2, entrambi gli argomenti, il passaggio a N3 e il ritorno a N1 dopo Alice. Usa almeno 760 secondi.

- Il modo 101 verifica i menu annidati di Ike, il vicolo e l'arrivo nel corridoio L10. Il modo 102 verifica la sequenza di L10, le quattro viste della finestra di L11 e la chiave di L12. Usa almeno 760 secondi per ciascuna prova.
- Il modo 103 verifica il blocco degli armadietti prima della chiave, un armadietto sbagliato, il numero 37, la lettera e la ricevuta per L15. Usa almeno 200 secondi.
- I modi 104–106 verificano Wellington e il bastone in L15, la requisizione e Alice in L16, gli indizi di L17 e l'urna in L18. Usa almeno 760 secondi.
- Il modo 107 verifica l'allineamento del bastone P67, la mappa dentro il bastone e il ripristino delle rotazioni da salvataggio. Abbinalo al modo 20.
- Per verificare anche la posizione del cursore disegnato nel fascicolo, usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA` su un desktop Windows con Pillow e la build separata disponibile. La prova apre il modo 67, muove il puntatore in due punti per schermata ed entra ed esce dai due dettagli. Aggiungi `surfacesdl` per SDL Surface e `--fullscreen` per lo schermo intero. Lo schermo intero OpenGL richiede anche DXcam 0.3 o successivo per la cattura.
- Il modo 108 verifica l'uso ripetuto della mappa del bastone in L17, la composizione della lente e il ritaglio ai due angoli. Dopo modifiche alla gestione dei dettagli abbinalo ai modi 34 e 39.
- Il modo 109 verifica i quadranti P73 e il ripristino delle coordinate. Il modo 110 prosegue nell'oculare, riproduce i filmati originali e verifica il trasferimento verso L20. Usa almeno 420 secondi per il modo 110. Dopo modifiche alla persistenza esegui anche i modi 20 e 107.
- Il modo 111 verifica le due facce del ritratto di L20, il salvataggio del timer dell'incendio e il ramo di sconfitta. Lo script Windows riavvia poi il gioco dal salvataggio e attende la scadenza reale. Il modo 112 verifica la ricerca negli armadietti e il ramo di fuga. Usa almeno 300 secondi per ciascuna prova. Abbina il modo 20 dopo modifiche al salvataggio e i modi 34 e 39 dopo modifiche ai dettagli.
- Il modo 113 verifica le lancette di P76, l'apertura dello sportello, il flag 251 e l'ingresso in L22 dopo CIN621A e CIN622A1. Usa almeno 180 secondi.
- I modi 114–117 verificano rispettivamente lo sparo a vuoto, Winslow, la Dalia e il tempo scaduto in P77. Il modo 118 conserva il tempo reale della sequenza e riproduce il finale vincente. Usa almeno 760 secondi per il modo 118.
- Il modo 119 verifica P68, lo scorrimento, lo spostamento di un frammento, la persistenza e l'apertura dei due telegrammi. Abbinalo al modo 20 dopo modifiche al salvataggio. Per verificare l'inventario e il trascinamento col mouse dal normale avvio, passa il salvataggio `blackdahlia.076` prodotto dal modo 119 a `tools/test-document-cursor.py` con `--telegram-save`.
- Il modo 120 esegue il percorso continuo dall'apertura fino a C09B in CD1B. Include il cassetto, la telefonata, i due documenti di Sullivan, l'album di Merylo, Finster e il deposito. Usa almeno 1600 secondi per includere tutti i filmati.
- Il modo 123 prosegue il modo 120 fino a Helen e al tavolo luminoso. Scrive il punto di ripresa `blackdahlia.076` all'ingresso di CD1B. Usa almeno 2550 secondi. Il modo 124 riprende dallo stesso slot con i dati acquisiti durante la partita. Passa la cartella di prova del modo 123 come percorso dei salvataggi.
- Il modo 125 accetta `-SaveFixture` con `blackdahlia.076` del modo 123. Prosegue dalla biblioteca a Louie passando dal deposito, dal santino e da Ernie. Usa almeno 1600 secondi. Scrive `blackdahlia.075` all'uscita dalla biblioteca. Il modo 126 riparte da quello slot con la stessa opzione e richiede almeno 760 secondi.
- I modi 125 e 126 scrivono `blackdahlia.074` al ritorno da Louie. Il modo 128 riparte da quel file con `-SaveFixture`, passa da Merylo e poi da C10B fino a C12A. Usa almeno 780 secondi. Il risultato è `blackdahlia.073`.
- Il modo 130 riparte da `blackdahlia.073` con `-SaveFixture` e verifica il colloquio a scuola, la mappa, le ceneri, la cassetta e lo sblocco di C15A. Usa almeno 720 secondi. Scrive `blackdahlia.072`.
- Il modo 131 riparte da `blackdahlia.072` con `-SaveFixture` e verifica la visita di C15A, il fiammifero acquisito in C10B, la telefonata di C17A, il carretto di C18A e le tre visite al vaso. Usa almeno 720 secondi. Scrive `blackdahlia.071`.
- Dopo modifiche a Salva o Ripristina, esegui il modo 20 e usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA --menu-save SAVE_077` su Windows con Pillow. Usa il salvataggio .077 del modo 20. La prova verifica la conferma originale, il ritorno alla stessa pagina dopo No, il caricamento dopo Sì, il nome e la sovrascrittura.
- Il modo 132 riparte da `blackdahlia.071` con `-SaveFixture`, torna dal vaso all'armadio, usa le due chiavi della cassetta per l'invito e il dente, ripete i colloqui di C13A e C15A e raggiunge CD2B. Usa almeno 660 secondi. Scrive `blackdahlia.070`.
- Dopo modifiche all'inventario, usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA --inventory-scroll` su Windows con Pillow. Avvia il modo 139 e verifica il rifiuto, l'area originale del sacco, il ritorno da P2, le due frecce, il pulsante Usa e l'avviso dell'inventario vuoto. Abbinalo ai modi 74 e 75 dopo modifiche al sacco.
- Il modo 133 riparte da `blackdahlia.070` con `-SaveFixture`, verifica la camminata alla cassaforte P11, il fascicolo, il lasciapassare, i colloqui a C21B e C26B e l'ingresso in C24B con l'invito di C19A. Usa almeno 880 secondi. Scrive `blackdahlia.069`.
- Il modo 136 riparte da `blackdahlia.069` con `-SaveFixture`, risolve P22, visita C21B per il colloquio e C12B per la piuma, quindi attraversa CD2C con il dente raccolto in C16A. Usa almeno 590 secondi. Scrive `blackdahlia.068`.
- Il modo 137 riparte da `blackdahlia.068` con `-SaveFixture`, percorre C22C, usa il disco, entra nel museo con la torcia, risolve P21 e raggiunge C30A attraverso la cartolina di CD3A. Usa almeno 650 secondi. Scrive `blackdahlia.067`.
- Il modo 142 verifica tutte le nove imposte P29. Il modo 143 è interattivo. Usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA --window-shutter` su Windows con Pillow per verificare il trascinamento parziale, la chiusura automatica e il rilascio risolutivo.
- Il modo 138 riparte da `blackdahlia.067` con `-SaveFixture`, esegue il primo colloquio e il sottomenu di Cassandra, attraversa P27 e la sequenza dei pianeti e arriva a D04A. Usa almeno 420 secondi. Scrive `blackdahlia.066`.
- Il modo 140 riparte da `blackdahlia.066` con `-SaveFixture`, vede anche il quarto e il settimo sasso, torna da Cassandra e parla con Sullivan prima del viaggio a C31A. Usa almeno 500 secondi. Scrive `blackdahlia.065`.
- Il modo 141 riparte da `blackdahlia.065`, verifica le 19 schede con Merylo, l'intervista su Hess, P35 e gli undici dettagli di C41A. Usa almeno 500 secondi. Scrive `blackdahlia.064`.
- Il modo 144 verifica l'interruttore e il ritorno dal panorama illuminato, la nona imposta, il battiscopa, la lettera, la busta e la richiesta della mappa. Usa almeno 200 secondi e abbina i modi 34 e 39 dopo modifiche ai dettagli.
- Il modo 145 riparte da `blackdahlia.064`, torna al fascicolo, sfoglia la scheda di Santini, apre C33A e C34A e raggiunge C35B attraverso CD3B. Usa almeno 520 secondi. Scrive `blackdahlia.063`. Il salvataggio di partenza deve includere AS3D4A e DE3D4A dai modi 140 e 141.
- Il modo 146 verifica il comando AGES 32, i limiti delle valvole e la soluzione di P32. Il modo 147 è interattivo. Usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA --pipe-valves` su Windows con Pillow per verificare il trascinamento, i manometri e la soluzione con il mouse.
- Il modo 148 verifica la bussola, le dieci camminate di C35B, il salvataggio prima dell'ultima porta, P32 e C37B. Usa almeno 200 secondi. Dopo modifiche alle camminate abbina i modi 8, 9, 10 e 20.
- Il modo 149 verifica il comando AGES 34 e la soluzione di P34. Il modo 150 è interattivo. Usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA --antechamber-bars` su Windows con Pillow per verificare le leve e il movimento delle sbarre con il mouse.
- Il modo 151 avvia CD3B e segue le valvole, la croce, Winslow e P34. Il modo 152 riparte da `blackdahlia.063` e scrive `blackdahlia.061` a C39B. Usa almeno 690 secondi per includere DW332IB2 e tutti i filmati del cimitero.
- Il modo 153 verifica la grata di C39B e il viaggio verso C41B con P35 già risolto. Usa almeno 160 secondi. Per il clic sul panorama esegui `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --graveyard-grate-save SAVE_061` con il salvataggio del modo 152.
- Il modo 155 verifica entrambe le posizioni dell'interruttore N9 e il suono della ventola. Il modo 156 verifica i movimenti di tutte e tre le leve di N13. Usa almeno 100 secondi.
- Il modo 121 verifica il menu originale e il clic su Opzioni. Su Windows, passa il salvataggio `blackdahlia.077` prodotto dal modo 20 a `tools/test-document-cursor.py` con `--menu-save` per provare anche il taccuino, il nome del salvataggio, l'annullamento, la sovrascrittura, il ripristino, Continua ed Esci senza usare i salvataggi personali.
- Dopo modifiche alla barra di gioco, passa lo stesso salvataggio a `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --toolbar-save SAVE_077`. La prova controlla tutte le otto evidenziazioni, il ritorno alla grafica di riposo, il clic sul bordo dell'Agenda e il puntatore nella Guida.
- Per il menu ScummVM usa `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --scummvm-menu-save SAVE_077`. La prova apre il menu con F5, salva in un nuovo slot temporaneo, ruota la camera e ripristina la posizione caricando dallo stesso menu. Abbina il modo 20 e, dopo modifiche alla pausa dei timer, i modi 47, 82 e 111.
- Per il censimento degli hotspot su immagini fisse usa `python tools/census-ages.py "GAME_DATA/BDAHLIA/SCRIPT" --static-cursors`. Il risultato elenca i blocchi e verifica la presenza delle risorse dei cursori numerati. Per le prove del puntatore abbina il fascicolo del modo 67, il menu da `--menu-save`, l'inventario da `--inventory-pages` e i modi dei singoli enigmi. Registra separatamente i casi osservati con il mouse.
- Dopo modifiche al volume musica, esegui il modo 121 e `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --music-slider`. La prova controlla la presa del pomello, entrambi i fine corsa, il mixer e il valore scritto nel profilo di test.
- Dopo modifiche alla grafica dei dialoghi, esegui i modi 7, 12, 26 e 46. Su Windows, usa anche `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA --dialogue`. La prova avvia il modo interattivo 122 e controlla il rosso a riposo, il nero su fondo 248 al passaggio, la scomparsa dell'evidenziazione, entrambe le frecce e il clic sulla quarta scelta.
- Il modo 127 riproduce il primo colloquio con Helen. Su Windows, `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA --subtitles` abilita i sottotitoli nella configurazione di prova e controlla la fascia di testo durante il filmato completo.
- Dopo modifiche alla Guida, esegui i modi 20, 50 e 57. Il test Windows `--menu-save` apre e chiude la Guida dalla barra e prova lo scorrimento se il testo supera dieci righe. Un salvataggio v12 apre la Guida generale e il salvataggio v13 del modo 20 mantiene il testo 424.
- Dopo modifiche ai tasti di Opzioni, usa anche i modi 121, 119 e 57. Con `--menu-save` la prova Windows rimappa l'inventario nel profilo ScummVM di prova, verifica che il tasto precedente non apra più l'inventario, usa il nuovo tasto e apre la barra con Esc.
- Usa le risorse dell'interfaccia installate con il gioco per menu, pannelli e cursori. Ricava geometria e interazioni dall'eseguibile originale e documenta gli elementi ancora da verificare.

- Il modo 154 riparte da blackdahlia.061, apre la grata, ottiene l'oggetto 131 di P36, torna da Cassandra, attraversa D04B e verifica l'arrivo a E02. Usa almeno 760 secondi con -SaveFixture per includere i filmati e scrivere .060.

- I modi 166 e 167 avviano rispettivamente le prove interattive della risposta al telefono e al conduttore. Usa python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA --text-prompt phone e --text-prompt conductor su Windows. Dopo cambiamenti al campo di risposta abbina i modi 18, 23, 36 e 81.

- Il modo 157 riparte da .060, attraversa P38–P42 e raggiunge E07 con torcia e bussola. Il modo 158 riparte da .059, arriva a E11 e risolve P44, usa il sacco raccolto in partita e risolve P2 prima di prendere il pugnale. Usa almeno 600 secondi per includere CIN413B e CIN414A.

- Dopo modifiche alla cabina C06B esegui il modo 23 e il test interattivo `--text-prompt phone`. Il test copre le fasce dello schermo, il clic originale di accesso al telefono, il movimento del puntatore sul disco e il ripristino del puntatore nella posizione corrente dopo aver chiuso il telefono.

- I modi 159–161 collegano E14 alla chiesa, alla base aerea, ai sei vagoni e all'ufficio del conduttore. Copia blackdahlia.058 con -SaveFixture e lancia i modi in ordine. Il modo 159 richiede almeno 1000 secondi per includere i filmati della chiesa e della base.

- Dopo modifiche a P2 esegui i modi 20, 74 e 75. Il modo 74 richiede almeno 420 secondi per includere CIN414A. Usa anche tools/test-document-cursor.py con --rune-mesh per verificare il reticolo sul telo, il cursore, la rotazione e il trascinamento all'interno di INVENTOR.PCX. tools/inspect-rune-mesh.py valida RUNES.PL in sola lettura.

- I modi 162 e 163 riprendono da blackdahlia.055. La cabina, il rientro dal conduttore, la soluzione di P59 e il passaggio ad Alice producono .054 e .053. Usa almeno 1000 secondi per includere tutti i filmati del modo 163.

- Il modo 173 apre la cassa P59 per il test Windows `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --winslow-crate`. La prova verifica il movimento dei pezzi alla pressione, il perno corto nel foro frontale, il cambio di vista al rilascio, la piastra bloccata dal perno e i 427 fotogrammi di JP5T3E dopo l'ultimo rilascio. Dopo modifiche a P59 esegui anche il modo 92, che verifica il recupero del perno con la piastra montata ed entrambi i percorsi verso il foro frontale.
- Il modo 210 usa `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --winslow-crate-save SAVE` per ripetere P59 da un salvataggio T03/N2 con il registro dei bagagli già letto. La prova copia il file nello slot 53 della cartella temporanea prima di percorrere la camminata fino alla cassa. Il modo 211 ripete lo stesso percorso con `tools/test-engine.ps1 -Modes 211 -SaveFixture blackdahlia.053`. Usa un timeout di almeno 160 secondi.
- Il test desktop di P59 controlla anche le orientazioni orizzontale e verticale del perno in mano e il rilascio della maniglia nel foro frontale. Dopo modifiche alla grafica di P59 verifica nel modo 92 anche I29/I2 sul coperchio e I46/I18/I34 per il perno lungo. Usa `tools/trace-p59.py --draws --hitboxes` con il PE italiano per le sequenze alternative.

- Per la soluzione di P2 col mouse passa `--rune-solution PERCORSO/mode-75.log` a tools/test-document-cursor.py. Rigenera il log con il modo 75 della stessa build per usare le coordinate dei 24 tasselli e alloggiamenti della proiezione corrente. Il modo 75 verifica anche un simbolo visibile sulla faccia esterna di ciascuna sede.

- I modi 164 e 165 riprendono da blackdahlia.053 con -SaveFixture. Il 164 verifica telefono, espresso e indagine sulle spedizioni e scrive .052. Il 165 prosegue con museo, Ike, polizia e Lizzie fino a CD6A e scrive .051. Usa almeno 1100 secondi per includere tutti i dialoghi e i filmati del modo 165.

- Dopo modifiche alle pagine dell'inventario, esegui tools/test-document-cursor.py con --inventory-pages su Windows. Il modo interattivo 174 verifica il trascinamento lungo i documenti originali, il puntatore, i trasferimenti fra pagine e la nota di INV1C. Abbinalo ai modi 12, 24, 34 e 39.
- Per l'oggetto «Invitato» (127), esegui i modi 20 e 178 e `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --invitation-save SAVE_064` con il salvataggio del modo 141. La prova verifica le otto pieghe e gli otto contorni, la riapertura, l'annullamento, il ripristino, l'apertura di un lembo indipendente prima dell'ultimo e la rotazione dopo una piega ampia. Abbina i modi 74 e 75 dopo modifiche al decodificatore MCG.

- Dopo modifiche alla rotazione continua, esegui il modo 8 e tools/test-document-cursor.py con --panorama-spin. Il modo interattivo 176 rilascia il tasto appena parte JPSPINEE, verifica che il filmato finisca in entrambe le direzioni e controlla il puntatore al ritorno. Dopo modifiche a L11 esegui anche --fire-escape-window e il modo 102 o la sequenza continua 168. Usa tools/inspect-panorama-projection.py con il PE italiano per ripetere il confronto della tabella di campionamento.
- Il modo 179 mette in coda il rilascio del mouse prima di avviare lo stesso riproduttore usato dal panorama. La prova automatica richiede che JPSPINEE arrivi alla fine.
- Dopo cambiamenti al volume dei filmati, aggiungi `-MovieAudio` a `tools/test-engine.ps1`. Il backend SDL disk cattura l'uscita del mixer di JPSPINEE con musica a zero e voci attive, poi con i volumi invertiti. Conserva le catture PCM fuori dal repository.

- I modi 168–172 riprendono da blackdahlia.051 con -SaveFixture e continuano fino a CIN623. Usano gli indizi ottenuti dal modo precedente. Il 169 richiede due viaggi dopo CIN608B per il lasciapassare. I modi 168, 169, 170 e 171 scrivono rispettivamente .050, .049, .048 e .047. Usa almeno 1250 secondi per includere i filmati lunghi di ciascun passaggio.

- Dopo modifiche alla ripetizione Smacker, esegui il modo 28 per C06S2A con raccordo e il modo 177 per C09S2 e C22S1 senza raccordo. Il modo 28 presenta 31 fotogrammi in due cicli. Il 177 ne presenta 60 per ciascuna risorsa in due cicli.
- Mantieni le righe duplicate come resa predefinita. L'opzione «Resa video originale» nelle opzioni di ScummVM attiva le righe nere alternate nei filmati interlacciati. Dopo modifiche alla presentazione esegui i modi 6, 9, 127 e 179, anche con `-OriginalVideo` per la modalità originale. Il modo 6 verifica tutti i segmenti IAVF e confronta le righe presentate nelle due modalità. Il modo 127 riproduce il colloquio di Helen e il modo 179 controlla la riproduzione completa dopo il rilascio del mouse. Verifica la casella e il salvataggio della preferenza con `tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --scummvm-video-save SAVE_077`.
- Il modo 198 verifica che MC330IB conservi il fotogramma e la palette per tutti i pacchetti vuoti in coda. Abbinalo al modo 138 per verificare il menu Sì/No di Cassandra lungo il percorso della partita.
- Il modo 200 verifica il portale del primo sogno con eventi del mouse e attraversa le viste D02S2–D02S5 fino al ritorno al corridoio. Abbinalo ai modi 20 e 57. Il modo 199 ripete il percorso sul desktop con `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --dream-passage`.
- Il modo 201 controlla i pixel della luce e le fasce nere di D02A, E05 ed E07, al centro e presso i due angoli. Verifica il PE italiano con `python tools/inspect-panorama-projection.py PE --dream-data GAME_DATA` per D02A e `--flashlight-data GAME_DATA` per E05. Lo strumento usa FFmpeg per leggere le maschere e Unicorn per il compositing originale.

- Per la prova reale di P77, usa tools/test-document-cursor.py con --finale-save e blackdahlia.047 prodotto dal modo 171. Avvia il gioco normalmente dal salvataggio, riproduce il filmato fino al mirino, usa il mouse sul bersaglio e verifica CIN623 e il ritorno al menu originale. La riproduzione di entrambi i filmati richiede alcuni minuti.

- Dopo modifiche alle coordinate degli hotspot dei dettagli, esegui tools/test-document-cursor.py per il fascicolo di Finster e con --text-prompt phone per i clic sul disco telefonico di C06B. Abbina i modi 12, 18, 23, 34, 36, 39 e 89 per verificare documenti, inventario e gli altri telefoni.

- Il modo 178 verifica il trascinamento del revolver, la raccolta della sua chiave, la cassetta, le anteprime Smacker e IAVF e le pagine degli oggetti nell'inventario. Dopo modifiche al rendering esegui anche tools/test-document-cursor.py con surfacesdl --inventory-pages per confrontare i colori con il PCX e verificare lo scorrimento col mouse.
- Dopo modifiche a P14 esegui i modi 178, 34 e 39. Il modo 178 prova i clic con la cassetta chiusa e il pulsante Usa prima della soluzione, trascina i controlli mascherati e verifica la raccolta separata dei due oggetti. I modi 34 e 39 verificano le serrature che usano gli oggetti.
- Per il revolver esegui anche `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --inventory-revolver`. Il modo interattivo 183 confronta tutti e sei i fotogrammi con il pacchetto PINV0 a scala 1:1 e verifica la zona di presa, il rilascio anticipato, le due pagine originali e la raccolta della chiave.
- Il modo 185 verifica entrambe le versioni dello sportello in C02A e C02B, l'uso della sicura, i due documenti e la riapertura. Per la prova con il mouse usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --office-cabinet`. Il modo 184 controlla il panorama, il tasto rimappato, la barra originale e il rifiuto dell'oggetto sbagliato.

- Il modo 186 collauda la raccolta del manufatto e dei pezzi di roccia, l’uso in E08 ed E10, le note e il ritorno alla cripta. In E08 verifica tutti i dettagli, i clic gemelli alla giunzione e il ciclo dello scudo. Usa almeno 200 secondi. Per il mouse nei modi 187 e 188 usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --crypt-object rocks` oppure `--crypt-object artifact`. Esegui le due prove con il mouse in successione. Dopo cambiamenti alla persistenza esegui il modo 20.
- Il modo 186 usa pressione e rilascio del mouse nel ciclo dei panorami di E08 ed E10. Verifica sia l'apertura dei dettagli, sia i trasferimenti verso E07 tramite le porte.

- Dopo modifiche al cassetto P0, esegui il modo 16 per il foglio, il flag 100 e la ripresa AGES. Il modo 189 verifica il trascinamento reale e i margini neri prima, durante e dopo lo spostamento con `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --revolver-drawer`.

- Il modo 190 confronta le foto evidenziate della prima mappa con le BBM originali. Usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --map-photos`. Dopo cambiamenti al caricamento delle foto esegui anche i modi 13, 19, 30, 50, 90 e 98.

- Il modo 194 verifica i codici degli enigmi con eventi di tastiera e il risultato AGES. Abbinalo al modo 22 per `leadhead` e al modo 20 per i salvataggi. Per il percorso di E09 dal dettaglio originale, usa `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --slider-code` con il modo 195.
- Per P46 usa anche `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --slider-solution`. Il modo 195 apre il dettaglio di E09. Il test verifica la collisione, il trascinamento breve, il fotogramma intermedio, il riallineamento del puntatore e l'audio del mixer. Libera i quattro angoli con 61 spostamenti di soluzione e due per richiudere e riaprire un angolo. Richiede tutti i 110 fotogrammi di JP409A.

- Il modo 196 verifica la selezione del bastone nell'inventario, il ritorno dopo Esc, `candycane` e la raccolta della mappa. Abbinalo ai modi 107, 194 e 20 dopo modifiche a P67.

- Per il censimento delle aree interattive dei panorami usa `python tools/census-ages.py "GAME_DATA/BDAHLIA/SCRIPT" --panorama-input`. Il modo 207 verifica i clic in C09B, C16, C16B, E09 ed E12. Usa almeno 420 secondi per includere i filmati della scala in entrambe le direzioni.

- Per i filmati nascosti esegui il modo 208 con almeno 250 secondi. Il test invia Maiusc e clic attraverso la coda eventi di ScummVM, verifica i cinque filmati completi e riproduce le due varianti del telescopio. Abbina 109 e 110 dopo modifiche a P73. Abbina 7, 81, 89 e 144 per il comportamento ordinario, 94 per l'archivio ABC e 179 per la rotazione. Usa `python tools/census-ages.py "GAME_DATA/BDAHLIA/SCRIPT" --shift-hotspots` per censire gli eventi che leggono Maiusc.

- Dopo modifiche alla riproduzione dopo P44 esegui i modi 72, 73 e 209. Il modo 209 riproduce l'ultimo trascinamento, lascia in coda il rilascio del mouse e richiede tutti i 181 fotogrammi di CIN411B prima dell'ingresso in E13. Usa almeno 100 secondi per il modo 209. Abbina il modo 179 dopo modifiche alla gestione dell'input nei filmati.

- Dopo modifiche alla presentazione dei filmati IAVF esegui il modo 74 con almeno 420 secondi, anche con `-OriginalVideo`. Il collaudo richiede CIN413C completo, il nero prima del primo fotogramma di CIN414A a 11.600 ms, tutti i 968 fotogrammi e l'ingresso in E14/N1.

- Dopo modifiche allo spago o al timer in T03 esegui i modi 82 e 83. Il collaudo preme Usa con il tempo di gioco di una partita ripresa e richiede tutti i 237 fotogrammi di JP5T3B. Abbina il modo 20 per il ripristino e il modo 81 per l'accesso al vagone bagagli.

- Il modo 215 verifica P78, l'accesso dal panorama C33A, i trasferimenti tra fori e mucchio e il ripristino del dettaglio. Usa il modo 216 tramite `python tools/test-document-cursor.py SCUMMVM_EXE GAME_DATA surfacesdl --santini-solitaire` per provare gli stessi comandi col mouse e verificare il reset alla riapertura. Abbina 34 e 39 dopo modifiche ai dettagli.
