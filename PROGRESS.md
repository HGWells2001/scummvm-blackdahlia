# Stato del motore Black Dahlia

Il motore riconosce i dati Windows esaminati. Il percorso principale è stato collaudato con salvataggi collegati dall'apertura originale al filmato vincente CIN623. Il collaudo usa i gestori AGES in modalità diagnostica e combina prove interattive in punti specifici. Restano da verificare l'intera partita con input reale, i rami facoltativi e la fedeltà visiva e sonora all'eseguibile originale.

## Funzionalità disponibili

- Rilevamento dell'edizione Windows esaminata dalla cartella dei dati con le sottocartelle `BDAHLIA` e `P1A`.
- Introduzione IAVF con audio PCM, menu di anteprima, panorami Smacker e PCX e puntatori BBM. I selettori di anteprima consentono di esplorare anche dettagli e filmati.
- Lettura delle tabelle, degli eventi e delle istruzioni AGES; esecuzione dell'apertura, delle interazioni supportate nell'ufficio e dei trasferimenti fra C02A e C01A tramite la prima mappa animata. Flag numerici booleani e flag della lista scene sono conservati nella sessione. Articolo, note naziste e note Pensky sono consultabili nei cassetti.
- I clic sulle aree di navigazione risolte funzionano anche senza premere **H**. I passaggi dedotti da gestori incompleti rimangono accessibili nella vista diagnostica e nel selettore **N**.
- Una transizione cerca il filmato e il panorama di destinazione sul disco corrente e poi sugli altri dischi, accettando un solo risultato. Per i filmati TSH riconosce anche l'alias SSK. Una transizione con un filmato richiesto indisponibile o ambiguo viene esclusa. Se la riproduzione fallisce, il motore resta nel panorama di partenza. Al ritorno da un dialogo la pressione del mouse viene azzerata.

## Lacune note

- Le viste diagnostiche possono ricavare una destinazione dalla fine di un gestore senza eseguirne le istruzioni precedenti. Nel percorso di gioco verificato si applicano gli ingressi e l'orientamento orizzontale; la componente verticale e il confronto del rendering e dei puntatori con l'originale restano aperti.
- La progressione richiede l'esecuzione dei gestori di ingresso, dei clic e degli altri eventi, oltre al riconoscimento delle relative condizioni e dei comandi nativi. Inventario, conversazioni, enigmi, audio di scena, menu di gioco, salvataggi, caricamenti e condizioni del finale non sono completi.
- Sono riconosciuti i dati nel layout esaminato. Altre edizioni e la lettura diretta da immagini disco non sono state verificate.

## Test e punto di ripresa

- Build Windows Release x64 con MSBuild, rilevamento con `--detect` e test `--boot-param=7` e `8` superati sui dati originali. Il test AGES ha convalidato 122 script, 3.069 gestori e 16.085 istruzioni. La prova ha usato il renderer OpenGL e l'audio SDL simulato.
- I test multimediali hanno riprodotto i 61 fotogrammi del panorama iniziale e un filmato di scena completo. Il catalogo ha aperto tutte le 261 voci, inclusi 116 panorami PCX, e ha risolto 429 riferimenti tra dischi. Il controllo IAVF ha aperto 41 file e 86 segmenti.
- La regressione della ricerca tra dischi verifica il passaggio a un filmato univoco su un altro disco, la precedenza dell'alias locale e il rifiuto di un nome presente su più dischi.
- `--boot-param=7` valida gli script AGES e le assegnazioni globali di avvio. `--boot-param=8` copre navigazione, proiezione, raccordo dei panorami, distinzione tra area normale e diagnostica, click e trascinamento, reset del mouse, due varianti condizionali e transizioni con più filmati. Il README elenca gli altri controlli di anteprima.
- La lettura dei file originali ha confermato che `BD.AEX` ha un breve gestore di avvio. Il gestore `start/INIT` in `C01A.AEX` contiene invece rami, assegnazioni, comandi multimediali e un possibile trasferimento a un altro script prima dell'ingresso in `N1`. Il codice attuale ricava solo la destinazione finale. Il prossimo intervento è identificare i comandi percorsi da una nuova partita in questo gestore e in `N1/INIT`, quindi verificare il flusso con la prima interazione reale.
- Per la posizione della camera, nell'eseguibile Windows la stringa diagnostica di `CENTERING` è a `0x48dada`, con riferimento a `0x40524f` secondo Ghidra. Questo riferimento è un punto di partenza statico per la semantica delle impostazioni di ingresso.

## Espressioni AGES e ripresa

- L'interprete valuta ora riferimenti a flag numerici, riferimenti per nome alla lista scene e gli operatori booleani AND, OR e NOT, anche annidati. La navigazione usa lo stesso valutatore per le condizioni il cui stato è disponibile. Il test `--boot-param=7` copre le condizioni di apertura e una scelta di dialogo del primo capitolo tramite i record originali.
- Build Windows Release x64, rilevamento e regressioni `--boot-param=7` e `8` riusciti dalla cartella originale. I collaudi usano OpenGL e audio SDL simulato. Per ripetere la build Windows nell'albero temporaneo di convalida, usare MSBuild 17, `Configuration=Release`, `Platform=x64` e `VcpkgEnableManifest=false` con le dipendenze vcpkg già presenti.
- Il [formato delle condizioni](docs/ages-expressions.md) registra gli indirizzi del dispatch Windows, la relazione tra chiamate, filmati e flag di scena e i comandi per riprodurre l'analisi sui propri dati.

## Sequenza di ingresso C01A

- L'interprete di ingresso ora segue salti, chiamate a filmati, flag nominali e numerici, predicato dello script precedente e trasferimenti. Restituisce al motore le azioni ordinate e la destinazione. Le modifiche ai flag diventano visibili al chiamante quando l'interpretazione trova un trasferimento supportato.
- Il test `--boot-param=7` esegue l'ingresso di `C01A` a partire da una nuova partita e nelle due varianti di ritorno. La nuova partita con flag nominali vuoti produce `bdintro.tsh`, l'impostazione della musica, il valore 5 per `SUBTITLE`, `bs101a.tsh` e il trasferimento in `C02A`. Il test verifica anche la risoluzione dei due filmati sui dischi. Con `bs101a` già impostato, il percorso entra invece in `N1`.
- Build Windows Release x64, rilevamento e test `--boot-param=7` e `8` superati con i dati originali. La verifica dell'ingresso copre l'ordine delle azioni, i flag e le destinazioni. La presentazione della sequenza di nuova partita resta da collaudare.

## Nuova partita

- **Nuova partita** è collegata al runtime di ingresso AGES. Esegue i trasferimenti `BD` → `C01A` → `C02A`, risolve i filmati dal disco, riproduce la musica Smacker e invia i campioni WAV al mixer. I record con parametri a zero per palette e schermo preparano lo stacco dopo i filmati di `C02A`. I flag di avvio alimentano la navigazione.
- Le viste diagnostiche restano accessibili dal menu **Panorami**. `--boot-param=9` percorre l'apertura e termina dopo aver verificato la destinazione prevista e presentato il primo panorama. Le prove usano OpenGL e audio SDL simulato.
- Build Windows Release x64, rilevamento e regressioni `--boot-param=7`, `8` e `9` riusciti. La prova di apertura ha completato senza salti i 16 segmenti di `BDINTRO.TSH` e tutti i fotogrammi di `BS101A.SSK` (1023), `CIN100A1.SSK` (346) e `CIN100A2.SSK` (111), poi ha presentato `C02S1.PCX` in `C02N1` a 2560×512 pixel. L'audio è stato instradato attraverso il mixer con il dispositivo SDL simulato.
- L'ingresso della nuova partita esegue anche `C02N1/INIT` a `0x1510`. Applica `BRIGHT=75` alla palette quando il flag 319 è spento e mostra il primo fotogramma al primo aggiornamento quando `INIT_DISPLAY=0`. La seconda coordinata di `NEXTNODE` centra il panorama alla colonna sorgente 2550 nella proiezione corrente. Restano da confrontare la proiezione, la palette e l'inquadratura verticale con quelle originali.
- Verificati la build Windows Release x64, il rilevamento e i test `--boot-param=7`, `8` e `9`. Il test AGES controlla entrambi gli stati del flag 319 nell'INIT. Il test di apertura ha riprodotto nuovamente tutti i filmati senza salti, convalidato le impostazioni iniziali e presentato il primo fotogramma di `C02N1`.

## Luce e rune nell'ufficio

- In `C02N1` la vista esegue `ACTIVE` e applica gli indici AGES di abilitazione. Il clic sull'interruttore alterna i due gestori originali, aggiorna il flag 319 e la luminosità, riproduce il campione e compone i BBM e i PCX sulla sorgente del panorama. I collegamenti di navigazione vengono rivalutati con il flag risultante.
- La luce rende disponibili le rune finché le condizioni originali lo consentono. Il gestore `runes` avvia `JP102A`, imposta i flag 104 e 122 e disabilita l'area dopo la scoperta. La composizione usa la palette della scena e un unico buffer proiettato per le pagine di scena supportate.
- La build Windows x64, il rilevamento e i test `--boot-param=7`, `8`, `9` e `10` sono riusciti. Il test dell'ufficio verifica il colpo sul rettangolo proiettato, il cambio di pixel del BBM, i flag e la riproduzione completa dei 439 fotogrammi di `JP102A.SSK` con audio SDL simulato. La regressione di apertura ha riprodotto tutti i filmati e mostrato il panorama dopo l'attivazione.

## Trasferimenti nell'ufficio

- `walk12` e `walk21` eseguono gli eventi AGES originali. Applicano la componente orizzontale di `CENTERING` prima del filmato e di `NEXTNODE` all'arrivo. La scelta del filmato di ritorno dipende dal flag della luce. Le viste `C02N1` e `N2` eseguono `INIT` quando vengono aperte e conservano i flag della partita. `C02N1` esegue anche `ACTIVE` per ripristinare immagini e aree attive.
- Build Windows Release x64, rilevamento e test `--boot-param=7`, `8`, `9`, `10` e `11` riusciti. Il nuovo test riproduce andata e ritorno con entrambi gli stati della luce e controlla l'orientamento orizzontale, i flag delle rune e l'abilitazione degli eventi durante l'ingresso. Il test di apertura completa continua a mostrare il primo panorama.
- Riprendere da `0x2a`, la chiamata a un blocco di dettaglio, e da `0x2f`, usato nei gestori di uscita da verificare. I blocchi del telefono e dei cassetti offrono casi concreti. La componente verticale delle coordinate e l'estensione dei trasferimenti oltre l'ufficio restano da implementare.

## Dettagli PCX dell'ufficio

- I clic sugli oggetti semplici eseguono le chiamate AGES ai blocchi di dettaglio. Sono supportati i PCX con un solo gestore di uscita, inclusi libri, vasi e teschio. Le aree di uscita leggono le coordinate con segno dello script e il ritorno ripristina il panorama e la sua luminosità.
- Il test `--boot-param=12` copre gli otto punti di ispezione dei due panorami, le cinque risorse PCX e il rifiuto dei clic fuori dall'area di uscita.
- Build Windows Release x64, rilevamento e regressioni AGES, navigazione, luce, rune, camminate e dettagli riusciti. Dopo le ultime modifiche al ritorno dal dettaglio sono stati ripetuti i test `7` e `12`. I collaudi usano OpenGL e audio SDL simulato. Il posizionamento dei dettagli è centrato nella finestra e richiede il confronto visivo con l'originale.
- Riprendere dai dettagli con più gestori e risorse SSK, dal telefono a `0x1e9b` e dai cassetti a `0x22f0` e `0x2625` in `C02A.AEX`. Occorrono chiamate annidate, raccolta dei documenti e restituzione al blocco chiamante.

## Apertura dei cassetti

- I blocchi di dettaglio possono riprodurre risorse SSK o SMK e conservare l'ultimo fotogramma fino al clic nell'area di uscita. Nel secondo panorama dell'ufficio si aprono il cassetto centrale e l'archivio. La selezione dell'uscita deriva dagli eventi AGES dei blocchi.
- Build Windows Release x64, rilevamento e regressioni `7` e `12` riusciti. I due filmati hanno riprodotto rispettivamente 55 e 50 fotogrammi prima del ritorno. Il test include nuovamente gli otto dettagli PCX. Il posizionamento delle viste animate è centrato e richiede confronto con l'originale.
- Le interazioni con i documenti all'interno dei cassetti e il telefono restano da implementare. Il passaggio successivo è eseguire le chiamate annidate e l'azione che segue il ritorno al cassetto.

## Articolo nel cassetto centrale

- Il cassetto centrale apre l'articolo `coi_article` tramite la chiamata AGES a `0x2394`. Alla chiusura viene eseguito il ripristino `C02Z4A.PCX` indicato dall'istruzione successiva. Il clic di uscita dal dettaglio annidato viene consumato prima di riprendere la vista chiamante.
- Build Windows Release x64, rilevamento e regressioni `7` e `12` riusciti. Il test comprende l'animazione di apertura, la chiamata al PCX dell'articolo e il ripristino del cassetto.
- Riprendere dai blocchi nominati `nazi_notes` a `0x23cc` e `pensky_notes` a `0x2958` in `C02A.AEX`. Sono blocchi di tipo 2 con INIT, pulsanti di uscita e navigazione fra pagine. `pensky_notes` contiene anche un evento ACTIVE. La raccolta e la consultazione dei documenti richiedono ancora sviluppo.

## Note con quattro pagine

- Il cassetto centrale apre `nazi_notes`, esegue l'INIT e permette di sfogliare le quattro pagine con i rettangoli dello script. I flag 301–304 guidano i rami originali e il pulsante avanti viene disabilitato all'ultima pagina. La chiusura ripristina il cassetto e conserva i flag modificati dal documento.
- Build Windows Release x64, rilevamento e test `7` e `12` superati. Il test passa dalla prima alla quarta pagina e ritorna alla prima, verifica il rifiuto di avanzare oltre l'ultima e chiude con l'evento sinistro previsto dallo script. Sono stati ripetuti anche l'apertura dei cassetti e dei dettagli semplici.
- I cambi di puntatore richiesti dall'opcode `0x13` sono letti e registrati nel log. L'immagine del puntatore resta da collegare. L'evento ACTIVE delle note Pensky usa `0x30`, chiarito nella sezione successiva.

## Note Pensky e attese AGES

- L'archivio apre `pensky_notes`, esegue INIT e ACTIVE, attende due secondi e avvia `vo102h.wav` sul canale voce. Le quattro pagine usano i flag 301–304 e conservano lo stato al ritorno nell'archivio. Il canale della voce viene fermato alla chiusura del documento.
- Correzione del reverse engineering: `0x30` attende in unità di 100 ms, senza modificare l'inventario. Indirizzi e provenienza del timer sono registrati in `docs/ages-expressions.md`.
- Build Windows Release x64, rilevamento automatico e test `7` e `12` riusciti. Il test controlla l'attesa di almeno 2000 ms e la voce attiva nel mixer, percorre avanti e indietro entrambi i documenti e ripristina i cassetti. Audio SDL simulato; confronto uditivo con l'originale ancora da effettuare.
- Riprendere dai puntatori dei documenti e dal telefono a `0x1e9b`. Inventario, raccolta, salvataggi, altri capitoli e verifica completa restano incompleti. ACTIVE viene eseguito una volta all'ingresso dei documenti supportati; il dispatch generale richiede ulteriore sviluppo.

## Puntatori dei documenti

- Le note naziste e Pensky applicano gli identificatori dei rettangoli e i cambi richiesti da `0x13`. Il pulsante sinistro mostra il puntatore di uscita sulla prima pagina e quello animato di navigazione sulle successive. Le aree disabilitate non selezionano il cursore. La chiusura ripristina il cursore del chiamante.
- Il lettore dei BBM supporta ByteRun1 e separa le strisce da 15 fotogrammi. L'animazione avanza a 20 fps, frequenza ricavata dal timer nativo. Restano da confrontare visivamente i puntatori con l'esecuzione originale e da estendere questa gestione agli altri dettagli.
- Build Windows Release x64, rilevamento e regressioni `7`, `8`, `12` riusciti. Il test dei documenti controlla la selezione tramite rettangolo, il cambio uscita/navigazione e l'avanzamento e avvolgimento dei fotogrammi. Il primo collaudo ha segnalato la compressione aggiuntiva, implementata prima della nuova esecuzione riuscita.
- `tools/test-engine.ps1` conserva la procedura di rilevamento e regressione, con log temporanei e limite di durata. `tools/inspect-pe-range.py` permette di ripetere l'ispezione limitata delle istruzioni native usando pefile e capstone. Nessun file originale è incluso.
- Riprendere dal telefono e dai comandi nativi della mappa, dal dispatch degli eventi e dalla raccolta. La giocabilità completa e i salvataggi restano da implementare e verificare.

## Prima mappa e ritorno da Sullivan

- Il comando nativo 100 apre la prima mappa dagli uffici C02N1 e C01A/N1. Le fotografie selezionabili dipendono dai flag 20–24; Esc e la selezione del luogo corrente chiudono la mappa. Il trasferimento esegue gli ingressi AGES e conserva flag e scene della partita. L'apertura e i trasferimenti condividono ora lo stesso esecutore di sequenze fra script.
- WMAP1.SMK fornisce la maschera animata di luminosità, raddoppiata e applicata al PCX tramite WMAP1.LTB. Il video viene ripetuto e la palette resta quella della mappa. Le destinazioni e le coordinate provengono dalla prima tabella nativa, documentata nelle note tecniche.
- L'operando `0x35` verifica la disponibilità di risposte nel menu locale. L'INIT dell'ufficio di Sullivan può quindi essere eseguito senza saltare il controllo che disattiva l'area quando il menu è esaurito. La scelta effettiva delle risposte e il dialogo restano da implementare.
- Build Windows Release x64 e rilevamento automatico riusciti. Il test `13` verifica i flag, i clic esterni e la selezione del luogo corrente, decodifica 31 fotogrammi della maschera su ogni apertura diagnostica e controlla che l'animazione vari. Inietta inoltre il clic nel panorama e la selezione sulla mappa nel normale percorso di input, riproduce tutti i 186 fotogrammi di W101A, presenta i 61 fotogrammi del panorama di Sullivan e verifica il trasferimento di ritorno a C02N1.
- Le regressioni `7`, `9` e `12` sono riuscite dopo l'estrazione dell'esecutore degli ingressi. L'apertura ha riprodotto nuovamente i 16 segmenti IAVF e tutti i filmati fino a C02N1. Dopo l'integrazione dell'illuminazione e del clic attraverso il normale input sono stati ripetuti `7`, `13` e `12`, tutti riusciti. I test usano OpenGL e audio SDL simulato.
- Limiti: è collegata soltanto la prima variante della mappa. Le altre varianti, i percorsi dei flag 256/257 e la scelta tramite CD restano aperti. Occorre confrontare visivamente composizione, foto aggiuntive e illuminazione delle selezioni con il runtime originale. Non è stata verificata l'intera storia.
- Riprendere dal dialogo di Sullivan: il comando `0x18` chiama il menu locale 1; le CHOICE richiedono selezione e ripresa del chiamante. Il ramo casefile usa anche l'assegnazione speciale ACTIVE, i documenti annidati e NOTEBOOK per l'invito. Telefono, inventario, salvataggi, altri capitoli e verifica completa rimangono incompleti.

## Puntatori nei dettagli e punto di ripresa

- Gli otto punti di ispezione PCX e i cassetti animati usano adesso i puntatori degli eventi AGES per uscire e aprire i documenti. Le viste annidate possiedono un livello separato di cursore e ripristinano quello del chiamante. Le aree relative ad azioni ancora non supportate non vengono presentate come interazioni funzionanti.
- I punti di aggancio dei cursori direzionali seguono la configurazione nativa, inclusi gli ancoraggi sui bordi. Il test `12` apre tutti i 23 identificatori nativi, verifica entrambe le strisce animate e ripete dettagli, cassetti, articolo e documenti annidati. Build Windows Release x64, rilevamento automatico e regressioni `7`, `12`, `13` tutti riusciti. Non è stato ripetuto il confronto visivo con il gioco originale.
- La build separata usata in questa sessione è in `%TEMP%/blackdahlia-scummvm-validation`: sorgenti ScummVM in `source`, soluzione in `build/scummvm.sln`, eseguibile in `build/Releasex64/scummvm.exe`. Prima di ricompilare copiare i file di `engines/blackdahlia` nell'omonima cartella dei sorgenti separati. MSBuild Visual Studio 2022, Release/x64, VcpkgEnableManifest=false. Le DLL sono in `D:/22/_BUILD_SCUMMVM_ALL_VS/vcpkg_installed/x64-windows/bin`.
- Ultimi log delle regressioni: `%TEMP%/blackdahlia-tests-c1737d1a483c4017bb8bf47e9e81f89f`. La prova completa di apertura riuscita è in `%TEMP%/blackdahlia-tests-65519bd55db4421bba2d8a3c86810cff/mode-9.log`. I percorsi temporanei possono essere rimossi dal sistema: codice delle prove e risultati sono conservati nel repository.
- Prossimo lavoro: implementare selezione CHOICE e sospensione/ripresa del gestore sul comando `0x18`, partendo da C01A/N1. Il menu locale 1 ha tre risposte. La richiesta dei documenti apre casefile a `0xb72`, il rapporto a `0xc46`, l'invito a `0xd50` e il blocco finster a `0xdd8`. Richiede ACTIVE, NOTEBOOK e chiamate annidate con effetti dopo il ritorno. Le nuove note tecniche precisano gli indirizzi e le operazioni native; non sostituire questi comandi con flag inventati.
- La completa giocabilità, gli altri capitoli, gli enigmi, inventario, taccuino, salvataggi/caricamenti e il finale rimangono incompleti. Nessuna verifica dall'inizio alla fine è stata effettuata. L'obiettivo resta aperto.

## Verifica conclusiva del checkpoint

- Sulla build finale sono passate anche le regressioni `8`, `10`, `11` (navigazione, luce/rune e camminate). Log: `%TEMP%/blackdahlia-tests-10709c311b9049faab3dcb562fe030df`. Nessuna modifica al motore dopo queste prove.
- L'impronta SHA-256 di BD_WIN._XE è rimasta `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`. Nel repository risultano soltanto codice, documentazione, licenza e strumenti. Le evidenze REA sono salvate fuori dal repository in `%TEMP%/blackdahlia-scummvm-validation/rea-checkpoint-51c93bb.json` (26 evidenze); le note tecniche conservano gli indirizzi riproducibili anche se il file temporaneo non fosse disponibile.
- `tools/census-ages.py` conserva il censimento riproducibile dei 122 script: 21.741 record includendo le intestazioni strutturali, da non confondere con le 16.085 istruzioni degli eventi. Fra i comandi da completare: 163 CHOICE, 64 aperture di menu e 62 operandi di risposta; i 242 comandi nativi includono molti ID oltre al solo 100 implementato per la prima mappa. Questo conteggio non misura la giocabilità.
- Il limite breve di Codex è prossimo alla riserva richiesta. Il lavoro si arresta al punto di ripresa descritto sopra; l'obiettivo resta attivo e incompleto. Ripartire da sospensione/ripresa AGES e dal dialogo di Sullivan, conservando tutti i percorsi verificati.

## Selezione AGES e ripresa dopo il menu

- L'interprete può enumerare le CHOICE valide, eseguire una scelta selezionata e riprendere il gestore dopo una chiamata `0x18`. Le etichette vengono lette dall'AEX locale. La ripresa rivaluta le condizioni con lo stato prodotto dalla scelta.
- Build Windows Release x64 e rilevamento riusciti. Le regressioni 7, 12 e 13 sono passate. La prova 7 controlla le due voci disponibili all'inizio, la scomparsa della prima dopo l'esecuzione, la comparsa della terza quando cambia la condizione, l'effetto di quella scelta e la disattivazione dell'area dopo l'esaurimento. I filmati vengono verificati come azioni AGES in questa prova. Log in `%TEMP%/blackdahlia-tests-4d584294637b4ab5bbac2ebe5a4f7568`.
- Proseguire con un gestore modale nell'interfaccia ScummVM che usi le scelte lette dall'AEX e applichi le azioni in ordine. Il ramo casefile richiede la sospensione anche durante le chiamate ai dettagli, oltre agli effetti ACTIVE e NOTEBOOK. Restano aperti i menu annidati, l'operando `0x37` e la verifica interattiva del dialogo. La verifica completa della partita è ancora da effettuare.

## Ripresa AGES dopo i dettagli

- I cassetti dell'ufficio sospendono il gestore quando apre un documento annidato. Alla chiusura riprendono dall'istruzione AGES successiva, con i flag correnti, e ridisegnano lo sfondo indicato dallo script. In caso di errore il chiamante ripristina stato e immagine.
- Rilevamento e regressioni 7, 12 e 13 passati con la build Windows Release x64. La prova 12 percorre articolo, note naziste e note Pensky dal cassetto o archivio fino al ritorno. Log in `%TEMP%/blackdahlia-tests-d1ea2d70053a4fedb59c46681020638f`.
- Riprendere dal fascicolo di Sullivan. La continuazione può ora rappresentare una chiamata a un dettaglio anche da un corpo CHOICE. Occorre eseguire ACTIVE e NOTEBOOK e gestire le ulteriori azioni al ritorno, poi usare il menu dall'area interattiva. Il percorso del fascicolo e la verifica integrale rimangono aperti.

## Taccuino e invito

- L'INIT dell'invito registra la nota 321, leggendo il testo da GAMETEXT.TF nell'installazione locale. Il flag 318 impedisce una seconda registrazione e viene conservato nella sessione insieme alla nota. Dal panorama si apre il taccuino con J tramite una finestra ScummVM.
- Compilazione Windows Release x64, rilevamento e regressioni 7, 12 e 13 riusciti. La prova 12 apre e chiude l'invito due volte attraverso il gestore dei documenti e verifica che venga registrata una sola nota. Controlla anche il rifiuto degli indici fuori tabella. Log in `%TEMP%/blackdahlia-tests-a7947813ec70442b85fe4d6831289c9c`.
- L'invito è raggiunto nel test diagnostico. Per raggiungerlo dalla partita restano la scelta di Sullivan, l'apertura del fascicolo e il ritorno dopo il dettaglio. Riprendere da ACTIVE a `0xa71` e `0xa9e`, dall'INIT del fascicolo a `0xb7d` e dalla chiamata all'invito a `0xbff` in C01A. Taccuino nei salvataggi e verifica integrale della giocabilità restano aperti.

## Fascicolo e invito annidato

- L'INIT del fascicolo di C01A a `0xb7d` riproduce BS101IC tramite la risorsa originale SSK e mostra la pagina indicata dallo script. Il gestore a `0xbff` apre l'invito. Alla chiusura riprende a `0xc05` con i flag aggiornati e ripristina l'immagine del fascicolo. La nota del figlio entra nello stato della partita alla chiusura riuscita del fascicolo.
- Compilazione Windows Release x64, rilevamento e regressioni 7, 12 e 13 riusciti. La prova 12 ha riprodotto 93 fotogrammi con una traccia audio, aperto l'invito dal fascicolo, verificato il ritorno e controllato che riaprire l'invito non duplicasse la nota. Log in `%TEMP%/blackdahlia-tests-4454bc79388f4adeae2ccfbec1de834f`.
- Riprendere dal menu del panorama C01A/N1. Occorre applicare ACTIVE attorno alla chiamata al fascicolo e collegare il menu all'area di dialogo. Il ramo del rapporto e il suo menu annidato richiedono verifica dedicata. I sottotitoli del filmato, i salvataggi e la verifica completa della partita restano aperti.

## Dialogo di Sullivan dal panorama

- Il clic sull'area di dialogo di C01A/N1 apre una finestra ScummVM con le risposte disponibili lette dall'AEX. La scelta del fascicolo sospende l'evento, apre il dettaglio, poi esegue le azioni di ripristino e torna al panorama. L'interprete rivaluta la disponibilità delle scelte dopo ogni risposta.
- Compilazione Windows Release x64, rilevamento e regressioni 7, 12 e 13 riusciti. La prova 12 richiama il gestore usato dal clic selezionando direttamente CHOICE a `0xa45`. Verifica il fascicolo, l'invito, il ritorno con l'area riabilitata e la nota senza duplicati. Il clic e la finestra di scelta non sono stati collaudati manualmente. Log in `%TEMP%/blackdahlia-tests-4060d0fa853748b8ab3b613345f9e899`.
- Riprendere dal rapporto C01A a `0xc46` e dal dettaglio annidato a `0xdd8`. Il rapporto ha un INIT con disattivazione condizionale e il dettaglio avvia un menu durante ACTIVE. Restano da verificare questi rami, i sottotitoli, i salvataggi e la partita completa.

## Rapporto, dialogo annidato e accesso a nuovi luoghi

- Dal fascicolo si può aprire il rapporto C01A a `0xc46`. Il suo INIT applica le condizioni originali delle aree e un evento apre il dettaglio `0xdd8`. L'ACTIVE di quel dettaglio riproduce il filmato introduttivo e apre il menu AGES nella stessa finestra ScummVM usata dal dialogo del panorama. Durante il ritorno il rapporto riesegue le condizioni con le scene appena riprodotte. I due eventi impostano i flag 22 e 23, associati a C03A e C05A nella prima mappa.
- Build Windows Release x64, rilevamento e regressioni 7, 12 e 13 passati. La prova 12 seleziona la prima risposta del menu annidato, riproduce 528, 569 e 230 fotogrammi dei tre filmati del rapporto, verifica la disattivazione delle aree, i flag e il ritorno al fascicolo. Log in `%TEMP%/blackdahlia-tests-8c52abef035845f5a08b7d2cbf6e689d`. La seconda risposta del menu e l'input manuale restano da collaudare.
- Riprendere verificando il viaggio dopo il rapporto. In C03A l'INIT di start a `0x18b9` imposta la musica, riproduce PAPER.WAV e CIN103A, poi sceglie il filmato successivo in base a PM103A prima del passaggio a `0x194e`. In C05A l'ingresso da `0x1832` usa anche `0x1c` e `0x28`, da analizzare prima di attivare la destinazione. I nuovi luoghi e il finale restano da collaudare.

## Entrata nella prima vista di C03A

- Il panorama N1 di C03A applica INIT e usa le aree interattive AGES della mappa e del dialogo. La prova 13 seleziona C03A nella mappa con il flag 22 attivo, esegue l'ingresso e presenta C03S1.SMK. Verifica l'orientamento orizzontale, il ramo W103A alla visita successiva a livello di interprete e la risoluzione del gestore del dialogo. Il dialogo e il ritorno non sono stati riprodotti interattivamente.
- Build Windows Release x64, rilevamento e regressioni 7 e 13 passati. Log in `%TEMP%/blackdahlia-tests-723396f62f6c431aa547c2eb0e28fa26`.
- Riprendere dalla prima conversazione di C03A, dal ramo del documento a `0x1aec` e dall'ingresso C05A a `0x1832`. Le note tecniche registrano gli indirizzi nativi per gli opcode multimediali `0x1c` e `0x28`. La progressione completa resta aperta.

## Entrata in C05A e audio ambientale

- L'ingresso dalla prima mappa esegue i comandi audio e multimediali di C05A. CIN104A viene registrato come scena vista. C04AMB resta in ripetizione al livello 50 dello script. N1 usa le aree AGES del panorama per dialogo, mappa e dettagli supportati.
- Build Windows Release x64, rilevamento e regressioni 7, 10 e 13 passati. La prova 13 seleziona la destinazione dopo avere attivato il flag 23, riproduce CIN104A e HF105A, mostra C05S1 e verifica nel mixer la ripetizione con volume 50%. La visita successiva è verificata a livello di interprete. Log in `%TEMP%/blackdahlia-tests-2be9f586b9044dedafc850dc41710137`.
- Riprendere dal menu principale di C05A a `0x1933`: il ramo a `0x195e` consulta il menu 2 e lo apre dopo il filmato. La scelta del sottomenu che imposta il flag 24 rende disponibile C06A. Restano da gestire le chiamate da menu a menu e da verificare dialogo, rientro interattivo, audio fuori dalle transizioni dirette e progressione completa.

## Sottomenu di C05A e sblocco di C06A

- Le scelte del panorama possono aprire un altro menu e riprendere poi il chiamante. L'host applica le azioni di ciascun segmento nell'ordine dello script e mantiene i flag lungo la sequenza. C05A riproduce HF105IB prima del sottomenu. La seconda risposta riproduce HF105IB2 e abilita C06A sulla mappa.
- Build Windows Release x64, rilevamento e regressioni 7, 12 e 13 passati. La prova 13 seleziona automaticamente le risposte a `0x195e` e `0x19b2`, riproduce i 949 e 559 fotogrammi, verifica il flag 24 e seleziona C06A sulla mappa. La 12 ripete il dialogo di Sullivan e i dettagli annidati. Log in `%TEMP%/blackdahlia-tests-e68cecbd66134291b34c7b4b904b0301`. Restano da collaudare il clic e la scelta manuale del sottomenu.
- Riprendere dal viaggio a C06A. L'INIT a `0x13ca` esegue CIN106A e W106A, poi entra in N2 a `0x1565`. La mappa di N2 è a `0x165a`. Le due camminate eseguono impostazioni di orientamento e passano ai blocchi `0x141c` e `0x167d`. Il gestore delle camminate attuale carica una destinazione PCX e va esteso ai panorami video. La progressione completa resta aperta.

## Ingresso e camminate in C06A

- C06A/N1, N2 e N3 vengono aperti come viste interattive. Il gestore condiviso delle camminate verifica il primo fotogramma dei panorami video di arrivo e applica l'orientamento orizzontale. Per centrare la sorgente durante una camminata usa il fotogramma corrente del panorama video.
- Build Windows Release x64, rilevamento e regressioni 7, 11 e 14 passati. La nuova prova 14 seleziona C06A dopo l'attivazione del flag 24, riproduce l'ingresso fino a N2 e percorre separatamente N2 → N1 e N2 → N3, con 70 e 75 fotogrammi nei filmati di camminata. La prova 11 verifica le camminate PCX dell'ufficio. Log in `%TEMP%/blackdahlia-tests-e6d79488ab4e427d8263f0b6b0ac93c6`.
- Riprendere dai dialoghi di C06A. N1 ha il gestore a `0x14c1`, con un filmato se il menu 0 non ha risposte e una chiamata al menu 0 altrimenti. N3 apre il menu 1 a `0x1717`. Verificare gli effetti narrativi, il ritorno dalle viste N1/N3, il passaggio alla mappa successiva e l'orientamento verticale. La giocabilità completa resta aperta.

## Checkpoint di ripresa dopo i ritorni di C06A

- La prova 14 copre ora entrambi i percorsi completi N2 → N1 → N2 e N2 → N3 → N2. Per ogni camminata carica il fotogramma della sorgente reale, verifica l'orientamento orizzontale e presenta il panorama di destinazione. Le coordinate di ritorno sono 10 da N1 e 1790 da N3, da NEXTNODE a `0x1531` e `0x176b`.
- Build Windows Release x64, rilevamento e regressioni 7 e 14 passati. Log in `%TEMP%/blackdahlia-tests-0e225c68bc5a4cb7b29cc40ad71d8cd4`. Il motore di gioco non cambia in questo checkpoint. La prova usa le camminate AGES originali attraverso il medesimo esecutore del gioco, con selezione diagnostica.
- Ripartire dal gestore di dialogo N1 a `0x14c1`, poi dal menu di N3 a `0x1717` in C06A.AEX. Leggere anche TODO.md. I salvataggi, il cambio di mappa e la giocabilità completa restano aperti. Build separata in `%TEMP%/blackdahlia-scummvm-validation`. Usare `tools/test-engine.ps1` per il rilevamento e i test rilevanti prima del push.

## Checkpoint di ripresa dopo i dialoghi di C06A

- N1 esegue entrambe le scelte e apre DW106PB dallo stesso clic quando il menu è vuoto. N3 riproduce E106IA e toglie il punto interattivo dopo il ritorno dalla scelta. Il panorama SMK viene sospeso durante le interazioni modali e riprende al loro termine. I sottotitoli originali restano da presentare.
- Build Windows Release x64, rilevamento e prove 7, 14 e 15 passati. La prova 15 verifica i flag di scena e la riapertura del ramo alternativo, con 210, 2430, 234 e 387 fotogrammi nelle quattro clip originali. La prova 14 verifica nuovamente le camminate. Log in `%TEMP%/blackdahlia-tests-b413dff568a1464f816f6e2ee63aab69`.
- Riprendere dal collegamento narrativo con C01A. DW106IB apre, con i prerequisiti del rapporto, la scelta di Sullivan a `0xab3` che imposta 105. Il successivo ingresso in C02A può trasferire a `desk_note` a `0x14a1`, con i flag 100, 102 e la scena JP102PH oltre a 105. La lista ACTIVE a `0x2231` è la fonte del flag 100. In `docs/ages-expressions.md` sono registrati il pacchetto PL, i riferimenti PE dei comandi 0 e 108 e il passaggio `desk_note` → CD1B → C09B. Implementare la lista, il percorso telefonico, la ripresa del gestore del cassetto e il trasferimento tra sezioni. La mappa 2, i salvataggi e il collaudo integrale sono ancora aperti.

## Checkpoint di ripresa dopo il cassetto in C02A

- Il punto interattivo del cassetto in C02N2 chiama l'evento ACTIVE AGES e carica le risorse di P0 direttamente da PUZZLE.PL. È possibile aprire il primo piano della lista, tornare al cassetto e selezionare la pistola per impostare il flag 100. Il motore riprende lo script con lo stato del dettaglio, riproduce la clip indicata e apre il secondo dettaglio. La geometria del trascinamento e il confronto visivo col runtime originale restano aperti.
- Build Windows Release x64, rilevamento e prove 7, 12 e 16 passati. Il modo 16 verifica l'apertura dal gestore di panorama, l'annullamento, l'interazione che imposta il flag 100 e il piano AGES che segue. La riproduzione integrale del ramo JP102B e la chiusura del secondo dettaglio sono ancora da verificare. Log in `%TEMP%/blackdahlia-tests-10e437dddf0948ba88b1bb48cea53b47`.
- Riprendere da C03A, punto interattivo `mug_book` a `0x1ad3`, che riproduce C03Z1A o C03Z1A2 secondo 102 e chiama il blocco a `0x1b43`. Il primo avanzamento della lista imposta 102 a `0x1f4e`. Usare il fotogramma finale della clip come pagina iniziale e analizzare la voce una tantum a `0x1c1e`. Il telefono richiede il comando 90 e il ramo SUCCESS che riproduce JP102PH. Gli indirizzi PE e le condizioni di CD1B sono in `docs/ages-expressions.md`. Rimangono da verificare la progressione oltre la prima mappa, gli enigmi e i salvataggi.

## Checkpoint di ripresa dopo l'album di C03A

- Il clic sull'album di C03A apre il dettaglio AGES dopo il filmato di avvicinamento. Il dettaglio conserva il fotogramma iniziale, usa pagine e puntatori originali e torna al panorama. Il primo avanzamento imposta 102. Il secondo ingresso esegue la clip alternativa e la voce JP103VO1 rimane una tantum.
- Build Windows Release x64, rilevamento e prove 7, 16 e 17 passati. La prova 17 percorre le pagine fino al limite, torna indietro e chiude nella prima visita e nella rivisita. Verifica 31 e 32 fotogrammi nelle clip di ingresso e lo stato del canale voce al termine dell'ACTIVE. Log in `%TEMP%/blackdahlia-tests-b21da03f477e40209d5631b074ea3633`.
- Riprendere dal telefono di C02N2. Il blocco è a `0x1e9b` e il suo ACTIVE invoca il comando 90 a `0x1ed8`. La sequenza a sei cifre e le condizioni di `desk_note` sono documentate in `docs/ages-expressions.md`. Implementare i tasti AGES, la risposta corretta che registra JP102PH, le risposte errate e il ritorno al panorama. Verificare il rientro in C02A e il passaggio a C09B, poi estendere la seconda mappa.

## Checkpoint di ripresa dopo il telefono di C02A

- Il telefono di C02N2 usa i punti interattivi originali e accetta anche la tastiera numerica. Riproduce le animazioni localizzate, il tono e le voci originali. Le risposte usano i gestori AGES e la conversazione registra JP102PH. Il confronto visivo con la composizione di palette dell'originale resta aperto.
- Build Windows Release x64, rilevamento e prove 7, 16, 17 e 18 passati. La prova 18 verifica l'annullamento dal chiamante, la composizione via tastiera, le due risposte errate a livello di piano e una risposta errata e una corretta in riproduzione. Verifica l'assenza di JP102PH dopo l'errore e la presenza dopo la chiamata corretta. Log in `%TEMP%/blackdahlia-tests-d8d317b8bdbb4a3db2d53c83e370d48b`.
- Riprendere dal passaggio C02A → `desk_note` → CD1B → C09B. DISKGEOG.DEF associa CD1B e C09B a 202, e BD.INI associa la sezione 2 a P1B. La mappa 2 del PE usa WMAP1B.PCX, WMAP1.SMK, WMAP1.LTB e i flag 25–30. Implementare il trasferimento a blocchi con vista fissa, il comando 108, la scelta della sezione disco e la seconda mappa. La prova 18 fornisce JP102PH e le prove 16 e 17 coprono i flag 100 e 102. Integrare anche l'ultima scelta di Sullivan e collaudare il percorso completo della prima mappa.

## Checkpoint di ripresa dopo il passaggio a CD1B

- Con i prerequisiti soddisfatti, l'ingresso in C02A seleziona `desk_note`, riproduce TRN102A.TSH e usa il fotogramma finale per il clic di uscita. CD1B applica i flag del nuovo capitolo e conduce al panorama C09N1 con i media di P1B. La seconda mappa usa WMAP1B, con i punti interattivi e le foto aggiuntive della variante Windows. La geografia usa DISKGEOG.DEF e BD.INI. Il comando 108 è accettato e la scrittura del salvataggio d'emergenza è ancora da collegare.
- Build Windows Release x64, rilevamento e prove 7, 13 e 19 passati. La prova 19 inizializza i prerequisiti, verifica l'effetto di togliere i flag numerici richiesti, riproduce i due segmenti di TRN102A e i filmati di C09B, rende il primo fotogramma del panorama nel percorso di gioco e verifica la seconda mappa. La prova 13 copre di nuovo gli ingressi della prima mappa. Log in `%TEMP%/blackdahlia-tests-d6c09d39d989474298346f85832c6292`.
- Riprendere dai salvataggi e dalle stanze di C09B. Il dialogo di Helen usa il menu a `0x313c`, la camminata verso il tavolo luminoso parte a `0x3403`, e le interazioni del tavolo chiamano il comando 8. Nella seconda mappa, C06B sblocca C07B tramite `good_call` a `0x13e8`. Verificare anche l'intero percorso fino a CD1B con tutti i prerequisiti ottenuti giocando. Mancano il seguito della progressione, gli enigmi e il collaudo dal primo avvio al finale.

## Checkpoint di ripresa dopo i salvataggi ScummVM

- Il formato ScummVM BDSV v1 conserva lo script e il panorama correnti, il blocco AGES e l'orientamento, luminosità, flag numerici e di scena, taccuino, musica e ambiente. Il caricamento convalida il formato e le risorse prima di sostituire lo stato. Sono collegati i comandi di salvataggio e caricamento del menu ScummVM, il caricamento dal menu di avvio e dallo slot del launcher. Il comando 108 richiede il salvataggio automatico dopo il trasferimento, secondo la configurazione ScummVM.
- Build Windows Release x64, rilevamento e prove 7, 16, 17 e 20 passati. La prova 20 scrive lo slot 77 in una directory temporanea, verifica i metadati, rifiuta la copia troncata e ricarica lo stato fino al panorama con taccuino e audio. Log in `%TEMP%/blackdahlia-tests-3f316c3dc2264d7fb80d08034aece8de`. Il collaudo manuale dei menu e dei punti d'emergenza rimane aperto.
- Riprendere dalla biblioteca di C09B e dalle altre destinazioni della seconda mappa. Verificare Helen, il cammino al tavolo luminoso e il ritorno. Per C06B, l'ACTIVE del telefono invoca il comando 4 a `0x1330` e il ramo `good_call` sblocca la foto 28 quando è già attivo il flag 208. Le interazioni d'inventario di quel ramo richiedono gli opcode `0x19` e `0x37`. Il percorso integrale e la persistenza dell'inventario futuro restano da verificare.

## Checkpoint di ripresa dopo la biblioteca di C09B

- Il motore apre gli scaffali e la lavagna, riproduce i primi due argomenti di Helen e mantiene il blocco del tavolo finché HS109ID è falso. Dopo il prerequisito sono collaudati la camminata di andata e ritorno e il trasferimento a N2 dal dialogo. La prova inizializza HS109ID per verificare questi due percorsi.
- Build Windows Release x64, rilevamento e prove 7, 14, 20 e 21 passati. Log in `%TEMP%/blackdahlia-tests-7badd873abdd4c069fc647e17584bcf0`.
- Riprendere dal tavolo luminoso P8. In C09B gli indirizzi AGES sono `0x35b0` e `0x3647`; i due gestori Windows sono `0x41d481` e `0x41e26d`. Ricostruire la progressione che attiva HS109ID e le interazioni d'inventario. Restano aperti i capitoli successivi e il collaudo dall'apertura al finale.

### Caricamento dal parametro di avvio

La prova 20 verifica anche un secondo processo avviato con `-x77`. Il motore apre direttamente C02A/C02N1 dal salvataggio temporaneo dello stesso collaudo. Prova Windows Release x64 passata con rilevamento automatico. Log in `%TEMP%/blackdahlia-tests-15af70e281334c078fafe69aff1c838a`. Riprendere dal tavolo P8 indicato sopra.

## Checkpoint di ripresa dopo il tavolo luminoso P8

- I due eventi originali di C09B aprono il tavolo in luce normale o rossa dal pacchetto P8. I 61 frammenti si possono spostare e le 30 maschere rosse seguono le loro posizioni. La prova 22 usa entrambi gli eventi, sposta un frammento e riproduce il filmato C09Z14 prima della vista rossa. Il salvataggio BDSV v2 conserva le posizioni spostate. Rimane da confrontare la resa interattiva con il gioco originale.
- La build Windows Release x64, il rilevamento automatico, i modi 22, 20 e 7 e il caricamento da launcher sono passati. Log in `%TEMP%/blackdahlia-tests-89130717d23c46b58972b44554f17ded`. Verificato anche l'avvio con uno slot BDSV v1 generato al checkpoint precedente. Log in `%TEMP%/blackdahlia-save-v1-6a070cfd4c6c4b1aadf8766c30fa4f04/startup.log`.
- Riprendere da WMAP2.AEX. L'INIT a `0x0449` controlla le scene GF106IA e HS109IC. Il ramo HS109IC imposta il primo flag mancante tra 323, 324 e 325, con la scrittura di 325 a `0x0536`. Il comando 999 segue a `0x0552`. Tracciare l'invocazione e il ritorno nel gestore della mappa del PE. In C09B, verificare il ramo di Helen a `0x3185` gated dal flag 325 e la transizione da HS109IC a HS109ID senza inizializzare artificialmente lo stato.
- Checkpoint preparato con quota settimanale residua all'1%. Il percorso completo, gli enigmi rimanenti e il finale richiedono sviluppo e verifica.

## Checkpoint di ripresa dopo WMAP2 e il libro di Helen

- La scelta di una nuova destinazione esegue lo script WMAP della sezione prima del trasferimento. Il comando AGES 999 restituisce il controllo al chiamante. WMAP2 avanza i contatori quando è già stata vista la relativa scena. Il modo 21 verifica che selezionare il luogo corrente lasci invariato il contatore, che tre trasferimenti validi attivino 323–325 in sequenza e che l'ultimo renda disponibile il dialogo sulle rune. Il test predispone HS109IC e HS109ID.
- Il ramo di rilettura riproduce HS109D2A, apre il dettaglio originale e riproduce HS109D2B al ritorno. Il modo 21 sfoglia le sei pagine in entrambi i sensi e verifica il rientro ai panorami e al tavolo. Build Windows Release x64, rilevamento e modi 7, 13, 19 e 21 passati. Log in `%TEMP%/blackdahlia-tests-d0cd41a91ceb4207a1110934df663d20`.
- Riprendere dalle interazioni che producono HS109IC e HS109ID nel corso della partita. Le voci 261, 262 e 264 di GAMETEXT.TF selezionano i segnali di C09N1 per lo schedario, la carta intestata e il sacco di rune. C02A e C02B raccolgono il sacco con il gestore `runes` a `0x1807`, dopo l'apertura del cassetto. Per proseguire verso CD2A, verificare il telefono di C06B, C07B e il documento 3 in INVENTOR.AEX.

## Checkpoint di ripresa dopo gli oggetti della biblioteca

- Il menu provvisorio I elenca gli oggetti a partire dai flag di possesso e dai nomi di GAMETEXT.TF. Le regole dell'originale instradano il sacco di rune e lo schedario verso i rispettivi eventi di Helen. Le interazioni riproducono HS109IC e HS109ID e il ramo dello schedario esegue il libro prima di riprendere il dialogo. Il test prende il sacco dal cassetto di C02B tramite i suoi eventi e predispone la disponibilità dello schedario, assegnato in C01A.
- Build Windows Release x64, rilevamento, modi 7, 20 e 21 e caricamento all'avvio passati. Il collaudo del modo 21 comprende i filmati originali, il blocco del riuso dello schedario, la rilettura e il rientro al tavolo. Log in `%TEMP%/blackdahlia-tests-fbcf24b78e5f49cab84304cd4d76b7bc`.
- Riprendere dal telefono di C06B e dalla risposta controllata da `0x19` e `0x37`. L'uso degli altri oggetti, la resa originale dell'inventario e il percorso in una partita continua dai primi capitoli restano da verificare.

## Checkpoint di ripresa dopo il telefono del deposito

- C06B ora segue i panorami N2–N5 fino alla vista fissa N6. Il motore legge il numero dal repertorio ricostruito, apre la richiesta originale del nome, riprende l'evento AGES con la risposta e riproduce JP106G o JP106H. Con JP106H torna a N5 e rende selezionabile C07B. Il modo 23 predispone le foto iniziali della seconda mappa e verifica due risposte e il passaggio da bloccato a selezionabile.
- Build Windows Release x64, rilevamento e modi 7, 18 e 23 passati. Log in `%TEMP%/blackdahlia-tests-f2e00f7a18a44e30bcb38005bcc6466c`. Restano da confrontare la resa della vista fissa e del campo di testo e da collaudare tutte le risposte ai numeri errati nel deposito.
- Riprendere da C07B. Il santino a `0x17bb` apre il dettaglio a `0x1a14`. Il clic sul santino assegna il flag 103 a `0x1a5e`. La lettura dell'oggetto `inv3` in INVENTOR.AEX assegna 29 a `0x1521` e sblocca C08B. La successiva scelta di partire da C07N2 richiede di ricostruire il collegamento con C08B e la foto destinata a Louie.

## Checkpoint di ripresa dopo il santino e lo sblocco di C08B

- In C07B si può prendere il santino dal dettaglio originale e sfogliarlo dalla voce dell'inventario I. Lo script originale mantiene la modifica visiva sul panorama, aggiorna i due lati del santino e rende selezionabile C08B quando si legge il retro. Il modo 24 predispone la disponibilità di C07B e collauda l'arrivo, la raccolta, l'ispezione e la seconda mappa.
- Build Windows Release x64, rilevamento e modi 7, 16, 17 e 24 passati. Log in `%TEMP%/blackdahlia-tests-d620b3aa7aac41319cf752e44fa39ac8`.
- Riprendere dall'INIT di C08B, dal dialogo di Ernie e dalla valigia. Il comando 7 a `0x1921` passa 106 al gestore originale a `0x41c888`, che carica il pacchetto P7. La foto di Ernie si usa in C07N2. Il ramo di C07B per rientrare da Louie verifica EE108IA e il flag 123. Il collaudo continuo fino a CD2A resta aperto.

## Checkpoint di ripresa dopo la correzione dei panorami

- La proiezione ordinaria usa la finestra originale 600×300 al centro dello schermo 640×480, le focali per larghezza ricavate dal PE e il campionamento cilindrico nativo. L'asse verticale parte dalla riga AGES per NEXTNODE e CENTERING. Il renderer, i clic e le aree diagnostiche usano la stessa trasformazione. Il formato BDSV v3 registra la quota verticale da ripristinare.
- Build Windows Release x64, rilevamento, modi 8, 10, 20 e 23 e caricamento da launcher passati. Log in `%TEMP%/blackdahlia-tests-ce3cb3b962df48c3bd4f34754302c9f0`. Verificato l'avvio separato con slot BDSV v1 e v2 dai rispettivi checkpoint precedenti. Log in `%TEMP%/blackdahlia-old-saves-55c9cde15f014050bdf6010dc57eafe6`.
- Anche il modo 9 è passato sulla build di questo checkpoint, fino a C02N1 con i filmati completi. Il primo tentativo a 260 secondi si era fermato per timeout. Log del tentativo con timeout di 600 secondi in `%TEMP%/blackdahlia-tests-d3a6ac44cb4042be898fe9909745bc73`.
- Riprendere con il confronto visivo dell'ufficio C02N1 e della biblioteca C09N1 nel runtime originale, incluse le coordinate del centro, i bordi e le aree di interazione. Verificare le modalità speciali e l'eventuale movimento verticale. Riprendere poi C08B e P7 dalle note in `docs/ages-expressions.md`. P7 è ancora da implementare. La foto è B8, nello strato inferiore della valigia, e la selezione originale assegna il flag 106.

## Checkpoint di ripresa dopo Ernie e la valigia P7

- C08B percorre l'arrivo, i tre panorami iniziali, le scelte di Ernie e il dettaglio del bancone. La valigia originale usa il pacchetto P7. Il giocatore trascina i fogli, scopre la foto, la osserva e la raccoglie. Il flag 106 la mantiene assente alla riapertura. Il modo 25 predispone i flag 28, 29 e 123, completa il dialogo, verifica il recupero e torna a Louie in C07N2 dalla mappa.
- Build Windows Release x64, rilevamento e modi 25, 8, 17 e 24 passati. Log in `%TEMP%/blackdahlia-tests-22bc2ab9ef1d439e96c168278c26f93e`.
- Una copia temporanea dell'eseguibile Windows originale ha aperto una finestra e si è chiusa con eccezione `c0000005` prima di raggiungere l'ufficio. Il confronto visivo con l'originale resta aperto. I dati originali sono stati usati in sola lettura.
- Riprendere dall'identificazione da Merylo in C03B, quindi dall'uso della foto con Louie e dal trasferimento C07B → C10B. Ricostruire poi l'incontro di C10B e il passaggio a CD2A.

## Checkpoint di ripresa dopo l'identificazione di Merylo

- C03B rende interattivo il panorama N1. L'originale abilita Merylo dopo la raccolta della fotografia e il dialogo PM103ID chiude la scelta quando è stato visto. Il modo 26 raggiunge C03B dalla mappa con il flag 26 predisposto, verifica il blocco prima della foto e riproduce il dialogo dopo aver impostato 106. Verifica inoltre la destinazione C10B restituita dall'interprete per il segnale di Louie.
- Build Windows Release x64, rilevamento e modi 26 e 7 passati. Log in `%TEMP%/blackdahlia-tests-b25a2bbe95a246708eecd60ecfe7a16a`.
- Riprendere dall'uso della foto in C07N2 attraverso l'inventario. La voce 266 di GAMETEXT.TF contiene il solo nome del nodo. Collegare il segnale generico agli effetti, al trasferimento effettivo in C10B e al relativo incontro. Il collaudo attuale interpreta quel ramo senza eseguire il trasferimento.

## Checkpoint di ripresa dopo il ciclo dei panorami animati

- I panorami Smacker con il fotogramma di raccordo ripartono dopo l'ultimo fotogramma. Il modo 28 ha proiettato i 32 fotogrammi di due cicli di C06S2A sullo stesso panorama.
- Build Windows Release x64, rilevamento, modi 28, 8, 10, 20 e 9 e caricamento da launcher passati. L'apertura completa arriva a C02N1. Log in `%TEMP%/blackdahlia-tests-eb595d468997466882a63ae415ea494c`.
- Il confronto visivo con il runtime originale resta aperto. Riprendere dall'uso della foto con Louie e dal trasferimento in C10B, come descritto nel checkpoint precedente.

## Checkpoint di ripresa dopo la consegna della foto a Louie

- L'inventario usa la destinazione C07N2 della voce 266. Prima dell'identificazione Louie riproduce LF107PA e lascia riprovare. Dopo PM103ID il ramo riproduce LF107IB, CIN110A e C10W4 e arriva a C10B/N1 nel disco P1B.
- Build Windows Release x64, rilevamento e modi 27, 7, 20 e 28 passati. Il modo 27 predispone la foto e abilita PM103ID dopo il rifiuto. Log in `%TEMP%/blackdahlia-tests-605dcfe689c244a6940bffc0dd404159`.
- Riprendere da C10B/N1 a `0x0a0e`. Il comando 109 registra il cursore 24. Le camminate portano a N2 o N3, poi a N2B o N3B. Il comando 9 usa C10S2AM o C10S3AM da P9. Dopo il segnale di vittoria, CD2A trasferisce a C12A.

## Checkpoint di ripresa dopo l'incontro di C10B

- C10B abilita i gestori interattivi in N1 e presenta le stanze N2 e N3, il mirino originale e il contatore azionato dagli script. Le sequenze a tempo sincronizzano le maschere del pacchetto P9 con il fotogramma mostrato. Il ramo di sconfitta torna al menu dopo il filmato. Il ramo di vittoria passa a CD2A e riproduce CIN2D1A e PM212A fino a C12A/N0.
- Build Windows Release x64, rilevamento, modi 7, 29 e 20 e caricamento da launcher passati. Il modo 29 parte dalle due sequenze a tempo e verifica la sconfitta di N3B e la vittoria di N2B. Log in `%TEMP%/blackdahlia-tests-d33645a8a4ee4132a06902a96f0b77dd`. Vanno collaudati i percorsi a partire dai clic originali di N1, l'esaurimento dei colpi e la resa visiva con il runtime originale.
- Riprendere da C12A/N0 a `0x1daa`. Il punto interattivo a `0x1f29` apre il menu 0 e i sottomenu 1 e 2. Quando il menu 0 si svuota, il gestore riproduce PM212B e C12W1 e trasferisce a N1. L'azione `toolbar` viene decodificata. L'interfaccia originale richiede ancora implementazione.

## Checkpoint di ripresa dopo le mappe di CD2A e CD2B

- Composizione con le immagini WMAP2A/WMAP2B, i fotogrammi di illuminazione originali e i flag di disponibilità indipendenti. Il modo 30 verifica entrambe le immagini, i 30 fotogrammi per ogni apertura, il luogo corrente, i luoghi bloccati, C13A e C26B. Il test predispone i flag delle due sezioni.
- Build Windows Release x64, rilevamento e modi 30, 13 e 19 passati. Log in `%TEMP%/blackdahlia-tests-443c62f57d374a778995e82520410592` e `%TEMP%/blackdahlia-tests-f20a3fdc36284f4e985ba5dfafba7db3`. Il primo tentativo del modo 13 era scaduto durante i filmati. Il tentativo con timeout di 360 secondi ha completato la sequenza.
- Riprendere da C12A/N0 e dagli eventi in C13A e C16A. Le mappe usano DISKGEOG.DEF e gli script WMAP3/4. Restano da verificare la resa delle foto con l'originale e il trasferimento effettivo in tutti i luoghi.

## Checkpoint di ripresa dopo il dialogo di C12A

- C12A/N0 mostra il filmato di sfondo e apre i menu AGES dall'area interattiva originale. Dopo la risposta, l'evento riproduce PM212B e C12W1 e apre N1 all'inquadratura dello script. N1 attiva i dettagli compatibili e la mappa numero 3.
- Build Windows Release x64, rilevamento e modi 31, 7 e 28 passati. Il modo 31 esegue CD2A e segue la risposta PM212IA1 fino al panorama. Log in `%TEMP%/blackdahlia-tests-e6d40b77c2b04f019fb846298188b810`.
- Riprendere dagli eventi C13A e C16A. Il ramo C13A a `0x1cc1` richiede CIN2D1B e BS213IB e assegna il flag 33 per C15A. CIN2D1B viene mostrato dal dettaglio delle ceneri di C16A a `0x1243`.

## Checkpoint di ripresa dopo la chiave e la serratura di C16A

- La prova 34 parte da C16A/N2 e verifica il pavimento, il prelievo della cassetta, l'apertura di INV18 e l'estrazione della chiave prima della serratura P15 e del dente. Il modo 33 parte con la chiave. Build Windows Release x64, rilevamento e modi 34, 33, 24, 17 e 7 passati. Log in `%TEMP%/blackdahlia-tests-3fe41c789a3a4daaaa619955e0e6d1ea`.
- Riprendere dal percorso di ingresso C13A → C16A, dalla scena delle ceneri e dal ritorno a C13A per sbloccare C15A. Il collaudo dei dettagli di C16A parte dal panorama della camera. Rimangono da verificare la visita intera, la seconda chiave e il percorso fino al finale.

## Ripresa al limite dell'1% residuo

- Il modo 32 ha eseguito i primi dialoghi di C13A, la camminata C16A/N1 → N2, CIN2D1B dalle ceneri, l'annotazione e BS213IB1 al ritorno, sbloccando C15A. Log in `%TEMP%/blackdahlia-tests-dafb26b1fcbe453d83750a16e1d4e6f4`. La dissolvenza musicale delle ceneri è ancora da riprodurre.
- Riprendere dall'ingresso di C15A sulla mappa 3. Analizzare DW215PC e lo sblocco seguente. Verificare anche la catena C12A → C13A → C16A → C13A → C15A attraverso la mappa, le due chiavi in INV18 e l'uso del dente. Il confronto visivo dei panorami con l'eseguibile originale e il collaudo fino al finale restano aperti.
- La build integrata Windows Release x64 ha superato rilevamento, modi 7, 8, 10, 20, 28 e 34 e caricamento da launcher. Log in `%TEMP%/blackdahlia-tests-479f02eb415b41c6950268ef8ee69b02`.

## Checkpoint dopo l'ingresso in C15A e il trasferimento a CD2B

- C15A apre il dialogo dal panorama originale e riproduce DW215PC quando il menu è esaurito. C15B attiva le viste N2–N4. Il modo 35 seleziona C15A dalla terza mappa, riproduce il primo dialogo e il filmato di risposta, poi predispone i prerequisiti del ritorno. Verifica che il solo flag 109 mancante impedisca il trasferimento e che impostarlo porti a C15B/N2. Build Windows Release x64, rilevamento e modi 35, 7 e 30 passati. Log in `%TEMP%/blackdahlia-tests-e98e0a4886ca45eea405cfecab59af76`.
- Riprendere da INV21, C17A e C19A per ottenere i prerequisiti senza predisporli. Collaudare integralmente le indagini dello studio C15B e la cassaforte.

## Checkpoint dopo il carretto di C18A

- C18A apre le due viste, l'ispezione del carretto e la raccolta della statuetta. La prova 37 verifica che l'area della statuetta abbia precedenza sull'uscita sovrapposta, poi esegue JP218E e raggiunge C19A. Il trasferimento consuma il flag 108 come da script.
- Build Windows Release x64, rilevamento e modi 37, 34, 24, 17, 7 e 28 passati. Log in `%TEMP%/blackdahlia-tests-fd9391d392ea48e9a05f0f20511de91d`.
- Riprendere dalle visite al vaso in C19A, poi dall'armadio e da C26A. Resta in collaudo la telefonata che conduce da C17A a C18A.

## Checkpoint dopo il vaso di C19A

- C19A attiva N1–N3 e i dettagli del vaso, con gli eventi originali su tre visite. La seconda riproduce CIN219B e sposta il giocatore a N2. Alla terza viene acquisito l'oggetto con flag 111. Il modo 38 verifica tutte le visite e le camminate senza predisporre i flag.
- Build Windows Release x64, rilevamento e modi 38 e 7 passati. Log in `%TEMP%/blackdahlia-tests-e14efba6959f479e9986760e953304e4`.
- Riprendere dall'armadio C19A e dall'invito con flag 109, poi dalla visita C26A e dal ritorno a C13A.

## Checkpoint dopo l'armadio di C19A

- Il modo 39 apre la cassetta nell'inventario, estrae le due chiavi e usa il sigillo per aprire l'armadio. Il dettaglio interno assegna il flag 109 quando viene esaminato l'invito. La prova predispone il solo possesso della cassetta e verifica entrambi i lati dell'invito.
- Build Windows Release x64, rilevamento e modi 39, 34 e 7 passati. Log in `%TEMP%/blackdahlia-tests-f3abbd1fe4b4447e81496ec7e70f33e6`.
- Riprendere dal collaudo congiunto della telefonata in C17A, dall'ultimo dialogo di C13A e dalla cassaforte di C15B.

## Checkpoint dopo il telefono di C17A

- Dall'inventario il fiammifero di C10B può essere aperto, richiuso e girato. Lo script abilita C17A. I dialoghi e i tasti del telefono usano le risorse originali. Una chiamata errata resta in C17A, quella corretta riproduce CIN217B e trasferisce a C18A.
- Nell'edizione locale HC217A.SSK ha un primo blocco di lunghezza non allineata. La correzione in memoria ha consentito di riprodurre tutti i 666 fotogrammi. Il modo 36 predispone il solo possesso del fiammifero e verifica la sequenza fino a C18A.
- Build Windows Release x64, rilevamento e modi 36, 39, 7, 18 e 23 passati. Log in `%TEMP%/blackdahlia-tests-72a56a062bad4577b6426f9a7d685b83`.
- Riprendere dai dialoghi di ritorno in C13A e C15A, dalla cassaforte di C15B e dalla verifica della catena continua da C10B.

## Checkpoint dopo la cassaforte di C15B

- La cassaforte P11 usa il quadrante a 60 posizioni, la maschera della maniglia e i suoni originali. Il modo 40 verifica che una rotazione incompleta lasci chiusa la cassaforte, poi la apre e ispeziona il lasciapassare e tutte le sei pagine del fascicolo. L'evento AGES assegna i flag 222, 42 e 120, scrive nel taccuino e porta a C12B/N1.
- Build Windows Release x64, rilevamento, modi 40, 7, 34, 39 e 20 e avvio da salvataggio passati. Log in `%TEMP%/blackdahlia-tests-743467eb0683472eaae5b3fcd0fbfc80`.
- Riprendere da C12B e dai dialoghi C21B e C26B. Collaudare anche la resa visiva eseguibile della cassaforte e lo studio C15B in una partita continua.

## Checkpoint dopo i dialoghi di ritorno in C13A e C15A

- Il modo 41 seleziona i due dialoghi aggiuntivi di C13A, ottiene il flag 38 e riproduce DW215IB, DW215IC e DW215ID dalle scelte di C15A. Verifica che il solo invito mancante impedisca il passaggio a CD2B. Predispone gli esiti delle indagini precedenti e l'invito, acquisiti separatamente nei modi 32, 36, 38 e 39.
- Build Windows Release x64, rilevamento e modi 41 e 7 passati. Log in `%TEMP%/blackdahlia-tests-da8b7edbbf7a46969b2be48fb3281304` e `%TEMP%/blackdahlia-tests-78b0ec95005f4d65a8265240671b4dc1`.
- Riprendere da C21B e C26B e collaudare un percorso continuo dalla raccolta dei prerequisiti a CD2B.

## Checkpoint dopo i colloqui di C21B e C26B

- C12B, C21B e C26B usano la navigazione e le interazioni AGES. I due colloqui iniziali di C21B sono verificati nel modo 42. Il modo 43 riprende da quei colloqui, raggiunge C26B, consegna l'invito con l'inventario e torna a C21B per sbloccare C24B. Predispone l'invito, acquisito nella prova 39.
- Build Windows Release x64, rilevamento e modi 42, 43, 7, 20 e 30 passati. Log in `%TEMP%/blackdahlia-tests-cc85838822284872ba52fac8f96aaa09`, `%TEMP%/blackdahlia-tests-22600a439e0f4b3daf7129b340613766` e `%TEMP%/blackdahlia-tests-0cef58ac90be4ee79a672a7a7c4cb0c3`.
- MUSIC=FADE programma il ritardo e la dissolvenza senza sospendere la scena. Il confronto uditivo con l'originale resta aperto. Riprendere dal sigillo di C24B, dal passaggio a C22B e dall'indizio legato al dente.

## Checkpoint al 5% residuo

- In C24B il sigillo P22 usa le cinque maschere originali. I trascinamenti ruotano le quattro colonne o fanno scorrere i pezzi. Il modo 44 verifica un movimento insufficiente, completa la combinazione, consuma il flag 116, imposta 117 e 43 e raggiunge C22B/C22N0. Predispone l'invito accettato, già verificato nel modo 43.
- I PBM di P22 hanno righe allineate a due byte. Il decoder locale preserva il passo della bitmap per immagini compresse e non compresse.
- Build Windows Release x64, rilevamento e modo 44 passati. Log in `%TEMP%/blackdahlia-tests-87dce5f2924d45c79f5f5cd5a20024d9`. Il movimento intermedio delle sfere e il confronto visivo con l'originale restano aperti.
- Riprendere dai prerequisiti di CD2C. C22B verifica i flag 112 e 113 a `0x04c1`. Il primo viene dal dente di C16A. Il secondo viene dalla piuma di C12B dopo il colloquio WP221ID. Quando manca un prerequisito, C22N0 deve restare accessibile, eseguire il filmato dopo due secondi e permettere di tornare sulla mappa. Lo stesso meccanismo serve al filmato differito di C26A. Il modo 45 è in collaudo.

## Ripresa all'1% residuo

- Ultimo percorso collaudato su main: sigillo P22 e trasferimento C24B → C22B. I dati originali sono rimasti in sola lettura.
- La modifica in collaudo è conservata nel ramo locale `codex/blackdahlia-cd2c-checkpoint`. Il modo 45 ha acquisito la piuma dal libro di C12B, scelto C22B dalla mappa e iniziato la sequenza CD2C. Il collaudo di arrivo a C22C/N1 è in corso. Controllare `%TEMP%/blackdahlia-tests-156b54a611474f15a2debac25a2a95ca/mode-45.log` prima di integrare il ramo su main. La prova predispone il dente e WP221ID.
- Riprendere dal ramo locale. Verificare il modo 45 e ricompilare dopo l'integrazione con P22. Poi abilitare il filmato differito e il ritorno alla mappa in C22B/C22N0, il ramo C26A e le interazioni di C22C. Proseguire con i capitoli successivi e il collaudo continuo dall'apertura al finale.

## Checkpoint dopo il trasferimento a CD2C

- Il libro di C12B apre il dettaglio della piuma dopo WP221ID. Lo script assegna 113 e riproduce VO212A. C22B usa la piuma e il dente (112) per passare a CD2C. La musica C22MUSIC.SMK viene letta dalla cartella originale condivisa BDAHLIA/SOUND.
- Build Windows Release x64, rilevamento e modi 45 e 7 passati. La prova 45 predispone il dente e WP221ID, raccoglie la piuma e raggiunge C22C/N1 con il flag 4 attivo e il 43 azzerato. Log in `%TEMP%/blackdahlia-tests-ae70c78aed614ffd9fd5d33d7b4b3a3f`.
- Riprendere da C22C/N1 e dal ramo C22B senza tutti gli indizi. Il trasferimento completo da una partita avviata senza flag predisposti resta da collaudare.

## Correzione del puntatore nei dialoghi

- La scelta degli argomenti usa una finestra disegnata dal motore con il puntatore originale. La riga sotto il mouse si evidenzia e si seleziona con un clic. Le descrizioni lunghe vanno a capo. Frecce, Invio, rotella ed Esc restano disponibili. Alla chiusura tornano schermata, palette e puntatore del panorama.
- I punti interattivi disponibili cambiano il puntatore nel panorama usando la stessa proiezione del clic. La rotazione ai bordi e il trascinamento mantengono i propri puntatori.
- Build Windows Release x64, rilevamento e modi 46, 26, 12, 8, 9, 10 e 20 passati. I modi 12, 26 e 46 selezionano gli argomenti attraverso la coda di eventi del mouse. Log in `%TEMP%/blackdahlia-tests-85d254d3474c4f62973d31602bc81479` e `%TEMP%/blackdahlia-tests-5b9d9b9f0b3c456aae43f6ec5d3c1370`. La disposizione originale dei menu resta da confrontare.

## Checkpoint dopo gli esterni C26A e C22B

- Gli eventi ACTIVE mantengono utilizzabili le aree della mappa durante il conto alla rovescia. C26A riproduce VO226B dopo cinque secondi. C22B riproduce VO222C dopo due secondi quando la storia resta in C22N0.
- Build Windows Release x64, rilevamento e modi 47, 10 e 7 passati. Il modo 47 verifica il segnale prima e dopo la scadenza, la riproduzione vocale e la disponibilità della mappa. Log in `%TEMP%/blackdahlia-tests-a003408f34964cd08ac8aa59d834047b`.
- Proseguire con C22C, i suoi oggetti e il trasferimento C23C. Verificare anche la selezione della mappa durante la voce in una partita continua.

## Checkpoint dopo l'apparecchio di C22C

- Il modo 48 percorre C22C da N1 a N3, raccoglie il disco durante l'evento ACTIVE di N2 e lo applica all'apparecchio dall'inventario. Gli occhiali attivano JP222C. Il collaudo raggiunge C23C/N1 con la torcia e il flag 48.
- Le istruzioni AGES di illuminazione caricano la tabella C23.LTB e la sequenza originale della torcia. L'apertura dell'inventario conserva le condizioni dell'apparecchio, compreso il flag 304.
- Build Windows Release x64, rilevamento, modi 48, 47, 20 e 7 e avvio da salvataggio passati. Log in `%TEMP%/blackdahlia-tests-a10a6928c3074d7f8a1596da7d37826b`.
- Riprendere dal cassetto del museo P21 in C23C/N2. Verificare anche la resa della torcia rispetto all'originale e il percorso continuo da CD2C.

- Sullo stesso binario sono passati anche i modi 8, 9 e 10, inclusa l'apertura completa. Log in `%TEMP%/blackdahlia-tests-933912160e2d4b4a89c270d18f884532`.

## Checkpoint dopo le mappe di CD3

- Le mappe di CD3A e CD3B usano WMAP3A/B.PCX, l'animazione WMAP3.SMK e i flag dei luoghi originali. I flag 256 e 257 danno a C30A e C30B l'ingresso exit_dreams attraverso il comando mappa.
- Build Windows Release x64, rilevamento e modi 50, 30, 7, 13 e 19 passati. Log in `%TEMP%/blackdahlia-tests-2665bbb01ba44a05aac1f171a71a2ddc` e `%TEMP%/blackdahlia-tests-a5df590f2f094435a198d8717755d40b`.
- Collaudare i percorsi dei sogni e i trasferimenti naturali da C30A. Estendere la mappa alle tre varianti finali.

## Checkpoint dopo il museo e la cartolina di CD3A

- In C23C si può camminare fino ai cassetti, aprirli nelle quattro viste e completare P21. Una chiusura prima della soluzione richiede di ricominciare la sequenza. La soluzione registra l'indizio nel taccuino, spegne la torcia e passa per C21C.
- L'ingresso di CD3A mostra la cartolina con la voce originale. Il clic conduce a C30A/N1 dopo CIN328A2 e il colloquio introduttivo. Il modo 49 riproduce questi passaggi e il primo panorama.
- Build Windows Release x64, rilevamento, modo 49 sulla modifica al museo e regressioni 50, 7, 20, 44 e avvio da salvataggio sulla build integrata. Log in `%TEMP%/blackdahlia-tests-33aa3c56898c43de8fd425495dfa6e59` e `%TEMP%/blackdahlia-tests-b73ae78986404f20a7bc8dbc83619200`.
- Riprendere dalle scelte di Cassandra, dal suo libro, dal passaggio a C29A e dai sogni. Resta il confronto visivo delle quattro viste di P21 e della cartolina.

## Ripresa dopo i colloqui di CD3A

- C29A e C30A espongono i loro punti interattivi in partita. Il modo 51 verifica il puntatore durante la scelta di Cassandra, entrambe le pagine del libro e la voce 334 nel taccuino. Il modo 52 seleziona C29A dalla mappa, sceglie due argomenti distinti con Sullivan e raggiunge la selezione di C31A dopo il flag 51.
- Build Windows Release x64 e rilevamento. Collaudi nei log `%TEMP%/blackdahlia-tests-6b37ec39bd07473fad7a5ddbcc23a457`. I modi 49 e 48 sono passati sulla build integrata precedente, nei log `%TEMP%/blackdahlia-tests-91ac125f56b34f51a45d09c80fac615a`.
- Riprendere da C31A/N1. Il suo ingresso è a `0x209d`; il primo argomento a `0x214c` chiama il fascicolo a `0x23d4`. Verificare le pagine, il blocco show_casefile e la voce del taccuino prima di avanzare.
- Il ramo GitHub `codex/blackdahlia-dreams-checkpoint` conserva la trance di Cassandra e l'ingresso D02A verificati dal modo 53. Integrare le modifiche a partire da main aggiornato. In D02A servono il contesto interattivo, la porta P27 del comando 27 a `0x09fe`, l'audio, le luci e l'uscita verso C30A o D03A. La partita continua fino al finale resta da verificare.

- Modi 52, 51 e 7 passati. La regressione del puntatore è passata anche nei modi 12, 26 e 46 sui dati originali. Log in `%TEMP%/blackdahlia-tests-627a4a169c714759a2c8f14c949a3a54`. La finestra di cinque ore aveva il 4% residuo durante la preparazione del punto di ripresa.

- Verifica finale prima dell'interruzione. Modi 8, 10, 20 e 28 passati sulla build Windows dell'ultimo motore, incluso l'avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-654ff9760c4a45e2a4684deb487d0703`. La correzione del puntatore è collaudata per Sullivan e Merylo, mentre il confronto visivo completo dei panorami con l'eseguibile originale resta aperto.

## Correzione del ritaglio verticale e del puntatore

- La camera rispetta l'inquadratura iniziale AGES e può scorrere sulla sorgente in verticale trascinando con il tasto sinistro o con le frecce. Gli hotspot, il disegno e la posizione salvata seguono la stessa inquadratura.
- Gli hotspot usano il puntatore definito nello script AGES, comprese le risorse animate. Il trascinamento mostra le risorse native nelle otto direzioni. I piccoli movimenti conservano il clic e il rilascio dopo un trascinamento evita di attivare l'hotspot.
- Build Windows Release x64, rilevamento, modi 8, 9, 10, 20 e 28 e avvio da salvataggio passati. Log in `%TEMP%/blackdahlia-tests-f4b0faeff60b4c54ad1c3598270cff3c`. Resta da confrontare la resa a schermo con l'originale in esecuzione.

- I modi 12, 26 e 46 confermano la selezione con il puntatore in Sullivan e Merylo dopo la modifica ai cursori. Log in `%TEMP%/blackdahlia-tests-8d4230858b3e4fa5888f90ad3458b2e3`.

## Ripresa dopo il fascicolo di C31A

- C31A espone l'interazione di Winslow. Le 19 schede aprono i dettagli originali e tornano all'indice. L'ultima riproduce PM331IF al primo accesso. I primi due colloqui aggiungono le voci 332 e 335 al taccuino, il medaglione 127 e il flag 55 per la torre.
- Build Windows Release x64, rilevamento e modi 54, 7, 34 e 39 passati. Log in `%TEMP%/blackdahlia-tests-0e4f881912fd4075ac1ab7baf2e0f853`.
- Riprendere dalle diramazioni di C31A, dalla visita alla torre C40 e dal primo sogno D02A. La visita alla torre è selezionabile sulla mappa. Gli altri rami di Winslow, le varianti delle schede dopo il ritorno da C32A e il percorso continuo restano da collaudare.

## Checkpoint dopo il puzzle della porta P27

- P27 carica lo sfondo, le sedici sedi, i dieci simboli, i due filmati laterali e i suoni da PUZZLE.PL. Sollevare e posare i simboli conserva la disposizione nel salvataggio. I salvataggi precedenti partono dalla disposizione iniziale. Il cambio di simbolo aggiorna subito anche il cursore personalizzato.
- Build Windows Release x64, rilevamento, modi 55, 20, 7 e 29 e avvio da salvataggio passati. Log in `%TEMP%/blackdahlia-tests-6b4a54093b424b068c94fa490b3b07b2`.
- Riprendere dall'aggancio del puzzle all'evento di D02A. La prova 55 parte direttamente dal puzzle. Restano da confrontare le animazioni dei simboli durante lo scambio e l'aspetto delle maschere sullo schermo originale.

## Ripresa dopo la torre C40

- C40 conserva la variante della mappa del capitolo in corso. Entrambi gli hotspot della porta aprono P35. Il puntatore segue le maschere dei sei pulsanti, un errore azzera la sequenza e la soluzione trasporta a C41A/N1.
- Build Windows Release x64, rilevamento, modi 56, 50 e 7 passati. Le regressioni 13, 19 e 30 sono passate con la stessa modifica alla mappa. Log in `%TEMP%/blackdahlia-tests-0d64c5c6606b47aaa9581e80d3f2da56` e `%TEMP%/blackdahlia-tests-9cc18fcca1274230ac071a6ffc18bc1c`.
- Riprendere dalle camminate di C41A verso N2 e N3, dai dettagli e dal mobile. Verificare anche la variante C41B partendo dalla mappa di CD3B.

## Ripresa dopo la visita al museo C41A

- I tre panorami di C41A sono interattivi. Si possono percorrere le tre camminate e aprire e chiudere gli undici dettagli originali degli oggetti esposti.
- Build Windows Release x64, rilevamento e modi 58, 7, 34 e 39 passati. Log in `%TEMP%/blackdahlia-tests-104dcf1150bb405d831c9ecc6e3f2130`.
- Riprendere dalla variante C41B. I panorami N4 e N5 contengono il ramo dei candelabri. Il comando 36 a `0x2005` avvia P36 e consegna il risultato al flag 233.

## Ripresa dopo la porta del primo sogno

- Il colloquio con Cassandra conduce a D02S1 e permette di giocare P27. La soluzione riproduce CIN3D2B e apre D03A. I filmati interattivi D03A usano le aree AGES e permettono di rientrare da Cassandra.
- Build Windows Release x64, rilevamento, modi 57, 56, 58, 55, 7 e 20 e avvio da salvataggio passati. Log in `%TEMP%/blackdahlia-tests-fefb5b3f419a4dd0b03527af28939c29`.
- Riprendere dai rami degli altri pianeti in D03A e dalle camminate laterali di D02A. La transizione tra filmati fissi, le dissolvenze e il ritorno da un salvataggio in D03A richiedono un collaudo dedicato.

## Ripresa dopo i candelabri C41B

- C41B da N1 a N2 usa le risorse della seconda parte di CD3. Dopo CIN339B2 si può aprire il dettaglio dei candelabri, ruotare le cinque parti nei due versi, risolvere P36, vedere JP341A e prendere l'oggetto 131.
- Build Windows Release x64, rilevamento e modi 59, 58, 7, 34 e 39 passati. Log in `%TEMP%/blackdahlia-tests-187c6389b0134b53b984e6b0f4eb50f1`.
- Riprendere dai nodi N4 e N5 di C41B dopo DE3D4B. Il modo 59 predispone l'esito CIN339B2. Restano da verificare la visita e il ritorno con i prerequisiti raggiunti in partita.

## Punto di ripresa a D04A

- D03A interpreta il passaggio dalla Terra con il punto nascosto a d03thule. La sequenza dei pianeti conserva la condizione AGES, riproduce CIN3D3A e W3D4A e arriva a D04A/N2. Il giocatore può ancora abbandonare il sogno usando le fasce di uscita.
- Build Windows Release x64, rilevamento, modi 60, 57, 7 e 8 passati. Log in `%TEMP%/blackdahlia-tests-cc2e5a64cda9452a81ee13a35da3e63a`.
- Riprendere da D04A/N2 al blocco `0x0800`. L'evento a `0x082c` riproduce la camminata verso il nodo a `0x0898`. Verificare luce, audio, scelte di uscita e continuità con il sogno successivo. Il ramo di C41B dopo DE3D4B e tutte le attività ancora aperte in TODO.md restano da completare.

- Verifica finale sulla stessa build. Modi 10, 20 e 28 e avvio da salvataggio passati con i log di D04A. Modi 12, 26 e 46 passati. I log dei dialoghi sono in `%TEMP%/blackdahlia-tests-f090f0a96ffd4becac472b6694a577b1`. L'ultima lettura della finestra di cinque ore dava l'1% residuo. La verifica della partita completa e il confronto visivo diretto dei panorami con l'eseguibile originale restano aperti.

## Ripresa dopo le visioni della vasca

- D04A e D04B usano la camminata originale, il ciclo audio della cascata e le aree AGES della vasca. D04A consente di rientrare da Cassandra. C30B offre la scelta di trance e D04B, con l'oggetto 131, riproduce DE3D4B e apre C41B/N4.
- Build Windows Release x64, rilevamento, modi 61, 60, 57, 7, 8, 10, 20 e 28 e avvio da salvataggio passati. Log in `%TEMP%/blackdahlia-tests-f47ece5be1af467ca194f68346871ae1`. Il modo 9 ha completato l'apertura sulla stessa build. Log in `%TEMP%/blackdahlia-tests-d0f644c859be41d0a0ca0f6f0ba2acca`.
- Riprendere da C41B/N4 a `0x1c8e`. La camminata a `0x1c9c` apre N5 e l'evento a `0x1e65` passa a CD4 dopo i filmati. Il modo 61 predispone l'oggetto 131 e la visione precedente di Cassandra. Restano da collaudare la loro acquisizione lungo un'unica partita e il ripristino all'interno della vasca.

## Ripresa all'ingresso del quarto disco

- I due vani segreti di C41B permettono il colloquio, la camminata N4 → N5, il filmato differito e il passaggio a CD4. Il quarto disco entra nel panorama N1 di E02 e registra la voce 326.
- Build Windows Release x64, rilevamento e modi 62, 59, 58, 47 e 7 passati. Log in `%TEMP%/blackdahlia-tests-7902fce41f79464f84e8d950707f2bda`.
- Riprendere da E02/N1 a `0x1656`. L'evento della serratura a `0x16de` invoca P39. Il modo 62 predispone DE3D4B, prodotto nel percorso della prova 61. La sequenza completa attraverso CD3B resta da verificare.

## Ripresa dopo la serratura di E02

- E02 presenta il dettaglio E02Z1 e la serratura P39 da entrambi i lati. La leva segue i collegamenti originali e le sequenze di P39_INI.INI aprono e richiudono le otto sbarre. L'esito imposta 234, riproduce CIN402A e apre E03/N1.
- Build Windows Release x64, rilevamento e modi 63, 7, 34 e 39 passati. Log in `%TEMP%/blackdahlia-tests-bd604f7887654cc48c80b4810c6b533b` e `%TEMP%/blackdahlia-tests-21fd9c9a4aec4bf38d927131cbb46a8d`.
- Riprendere da E03/N1 a `0x0b16`. La prima porta a `0x0b4c` apre il puzzle delle chiavi P40. Le due porte successive usano P41 e P42. Verificare anche la resa della leva e dei suoni di P39 sull'eseguibile originale.

## Ripresa dopo la prima porta di E03

- P40 permette di spostare e girare le otto chiavi. Le compatibilità e l'ordine finale si leggono da P40.INI. E03 mostra i filmati della prima porta, la battuta e il dettaglio interattivo del tesoro.
- Build Windows Release x64, rilevamento e modi 64, 7, 34 e 39 passati. Log in `%TEMP%/blackdahlia-tests-514afc3b0a3e4843b09a6da985f0da6d`.
- Riprendere dalla seconda porta a `0x0d3d` e dalla terza a `0x0f54`. Il ramo `dahlia_treasure` deve raggiungere E05 con tutti gli esiti ottenuti in partita.

## Ripresa dopo la seconda porta di E03

- P41 legge pesi e somma richiesta da P41.INI. Il braccio torna indietro dopo una somma errata. Otto avanzamenti corretti impostano 236 e i filmati della seconda porta portano al tesoro.
- Build Windows Release x64, rilevamento e modi 65, 64, 7, 34 e 39 passati. Log in `%TEMP%/blackdahlia-tests-2fab418b36e74e6688bcc4068654b77d`.
- Riprendere dalla terza porta a `0x0f54`. P42 salva 237–239, riproduce P42ROPE.TSH e permette di raggiungere E05 dal dettaglio `dahlia_treasure`.

## Ripresa della terza porta di E03

- Punto di ripristino sul ramo `codex/blackdahlia-p42-checkpoint`, a partire dalla seconda porta collaudata su main. P42 ha il caricamento delle risorse, la selezione tramite maschere, i tre flag e il filmato della corda. Build Windows Release x64 riuscita.
- Il primo collaudo del modo 66 ha raggiunto il tesoro della seconda porta e poi si è fermato. La versione successiva cerca l'evento della terza porta tramite l'offset `0x0f54` e aggiunge messaggi per distinguere il gestore AGES, la decodifica delle risorse e il trasferimento.
- Ripetere il modo 66 e leggere il primo messaggio di errore dopo P41. Confermare i flag 237–239, l'arrivo a E05 e i modi 7, 34 e 39 prima di integrare il ramo in main.
- L'ingresso di E05 è a `0x0931` e richiama la tabella di illuminazione, la torcia e il salvataggio d'emergenza. Il primo ambiente del ramo ordinario è a `0x0ca9`. Verificare anche la resa dell'argano nell'eseguibile originale.

## Ripresa dopo la terza porta di E03

- La build Windows Release x64 ha superato rilevamento e modi 66, 7, 34 e 39. Il modo 66 ha verificato la riattivazione del primo comando, P42ROPE.TSH, la terza porta, la Dalia e il trasferimento a E05. Log in `%TEMP%/blackdahlia-tests-60846e41c668492788c6c381a79365c3` e `%TEMP%/blackdahlia-tests-08329271fda346afa3e7f3a4ec81b91a`.
- Riprendere da E05, inizializzazione a `0x0931` e primo panorama a `0x0ca9`. Verificare torcia, transizioni, inseguimento, sconfitta e finale. Per P42 restano il confronto visivo con l'originale e la ripresa da salvataggio dopo l'uscita dall'argano.

## Puntatore nei documenti e nelle schermate statiche

- Il motore aggiorna lo schermo anche quando cambiano solo la posizione e il fotogramma del puntatore. Il fascicolo, i dettagli annidati, le attese AGES e le altre schermate statiche interessate continuano a presentare il cursore senza ridisegnare la risorsa della pagina.
- Build Windows Release x64 e rilevamento riusciti. Verifica nella finestra OpenGL con il modo 67 sul fascicolo araldico di Finster, sul rapporto, sull'invito e al ritorno al fascicolo. Log in `%TEMP%/blackdahlia-live-cursor-66039f060d294546a191c32da0781102`.
- Regressioni superate nei modi 7, 12, 16, 17, 18, 22, 23, 25, 26, 31, 34, 39, 40, 44 e 46. Log in `%TEMP%/blackdahlia-tests-170674a5c4b74b89b334eb985497ab6c`, `%TEMP%/blackdahlia-tests-bcf1b9ee2db848149045de22d7967bb4` e `%TEMP%/blackdahlia-tests-8a5886512a654cd2b9aaa697203b54b4`.
- Riprendere il quarto disco. Il dispatch del PE conferma P38 per E02, P39–P41 per E03 e P42 per E05. Il trasferimento a E05/N2 è già collaudato. Resta da verificare la sequenza con le assegnazioni originali e proseguire da E05 verso E07.

## Assegnazioni originali del quarto disco

- Il PE e gli script confermano P38 in E02, P39–P41 nelle tre porte di E03 e P42 in E05. Questa sezione corregge le assegnazioni delle prove precedenti. P38 compone sette pianeti dai dati originali e propaga il trascinamento alle orbite secondo P38.INI.
- La build Windows Release x64 del quarto disco ha superato rilevamento e modi 7, 34, 39, 63 e 66. La prova 63 risolve P38 da E02. La prova 66 attraversa le tre porte con P39, P40 e P41, prende la Dalia e raggiunge E05/N2. Log in `%TEMP%/blackdahlia-tests-9d01354629054539aca1a1c051c69765` e `%TEMP%/blackdahlia-tests-29db0a5d50f44715bac0169fc97d2869`. Rilevamento e modo 7 sulla build con entrambi i checkpoint in `%TEMP%/blackdahlia-tests-443526739b2f4deab41bf83349ae4a31`.
- Riprendere da E05/N2. Il comando 43 osserva il puntatore in N3 e il comando 42 apre P42 in N4 con i flag 239–241. Restano da verificare la camminata, i rami della sconfitta e del passaggio a E07 e il confronto visivo di P38.

## Ripresa dall'argano di E05

- E05 permette di seguire i collegamenti N2 → N3 → N2 → N1 → N4. La torcia in N3 rivela l'indizio quando il puntatore rimane nell'area dell'argano. In N4 il comando 42 apre P42. Dopo la discesa della corda lo script sceglie la camminata verso N1B. Il caricamento di un salvataggio in E05 ricarica la tabella e i fotogrammi della torcia.
- Build Windows Release x64, rilevamento, modi 68, 7, 20, 48 e avvio da salvataggio superati. Log in `%TEMP%/blackdahlia-tests-85483a4dc47940529986718aa326751d`.
- Riprendere dall'evento a `0x0ba3` di N1B. Con entrambi i comandi ancora attivi si apre il ramo E05LOSE e il comando 999. Con 239 attivo e 240 spento si riproduce CIN405E e si entra in E07. Il ripristino specifico di E05 e i due esiti restano da collaudare.

## Ripresa dalla cripta E07

- La trappola di E05 termina la partita dopo i filmati originali. Tornando all'argano e spegnendo il comando destro, la scena a N1B porta invece a E07/N1. Il motore decodifica TORCH.SMK e ruota la bussola rispetto all'angolo AGES. L'orientamento iniziale e la colonna di riferimento sono inclusi nella versione 5 dei salvataggi.
- Build Windows Release x64, rilevamento, modi 69, 70, 7 e 20 e avvio da salvataggio passati. Log rispettivamente in `%TEMP%/blackdahlia-tests-17c918b84cd448ecb3e3abb45941e4ef`, `%TEMP%/blackdahlia-tests-f24c961faaec47b387962ed915ef0a0e` e `%TEMP%/blackdahlia-tests-c1e51e5edbfa40f59c2e31f72558378c`. La build ha aperto anche un salvataggio creato con la versione 4. Log in `%TEMP%/blackdahlia-v4-to-v5-a6c535328b3f4a5a8a48db471ce04a86`.
- Riprendere da E07/N1. Il percorso più breve per la terza porta di E11 segue N2, N17, N18, N6 e N19. Verificare ingresso nel tempio, il ripristino in una stanza con angolo diverso da zero, le altre diramazioni della cripta e il confronto con l'eseguibile originale.

## Ripresa dalla terza porta del tempio

- Build Windows Release x64, rilevamento e modo 71 superati. Il percorso passa da E07/N1 a N2, N17, N18, N6 e N19. Il modo 71 ricarica il salvataggio con bussola a 300 gradi prima di raggiungere E11/N1 tramite la terza porta. Log in `%TEMP%/blackdahlia-tests-7830c049d65c4e3d8fdf5a02118065f0`.
- Riprendere da E11/N1 a `0x0c6f`. Il ramo `codex/blackdahlia-temple-checkpoint` conserva P44. Il modo 72 ha collaudato i sedici cilindri e il flag 243 nella build di sviluppo. Verificare l'accesso a N2, i quattro hotspot AGES, la persistenza e il trasferimento a E13.

## Ripresa dopo i cilindri del tempio E11

- Il comando AGES 44 apre ciascuna faccia di P44 dal rispettivo hotspot di E11/N2. I sedici cilindri avanzano per trascinamento, le posizioni persistono nei salvataggi versione 6 e il flag 243 scatta dopo il completamento di tutte le facce.
- Build Windows Release x64, rilevamento, modi 73, 72, 7 e 20 e avvio da salvataggio superati. Il modo 73 percorre la cripta, attraversa E11/N1, risolve i quattro hotspot di E11/N2 con un salvataggio dopo la prima faccia e verifica i filmati e il trasferimento a E13/N1. Log in `%TEMP%/blackdahlia-tests-8a894808d1ea41088fb0ab178498c553`.
- Riprendere da E13/N1 a `0x1371`. I rami da verificare includono il sacco di rune sul dettaglio di N2, i tre inserti animati di N3 e N5, gli occhiali e il pugnale che avvia E14. Restano le porte alternative della cripta e il confronto visivo di P44 con il gioco originale.

## Ripresa dalla chiesa E14

- E13 apre la cripta dell’abate, il dettaglio del sarcofago, i tre inserti animati, gli occhiali e il pugnale. P2 è accessibile dall’inventario e il suo risultato abilita l’uso del sacco nel sarcofago. La vista di P2 è bidimensionale e usa le risorse originali. Le posizioni delle rune sono incluse nel salvataggio versione 7.
- Build Windows Release x64 e rilevamento riusciti. I modi 75, 74 e 7 sono passati. Il modo 74 parte da E13 con il sacco già in inventario, verifica entrambi gli esiti di E13Z7, risolve P2, ricarica le posizioni, allinea i tre inserti e raggiunge E14. Log in `%TEMP%/blackdahlia-tests-219354f9f43d4f1799ff5cd6f8c48644`. Il modo 28 ha verificato due cicli Smacker in `%TEMP%/blackdahlia-tests-64b3bec971ca46c9b2096d601f00e359`.
- Riprendere da E14/N1 a `0x2076`. Il menu di Von Hess a `0x2083` ha due argomenti e il clic successivo porta a E16. E16/N1 abilita il baule dopo i due colloqui con Jennings. Il comando 52 usa le due clip di P52, poi le lettere trasferiscono a CD5A.

## Ripresa dal treno

- E14 riproduce il colloquio di Von Hess. In E16 le due risposte di Jennings abilitano il baule. P52 usa i fotogrammi originali e una maschera per il trascinamento del vassoio. Le lettere proseguono l’evento AGES dopo la chiusura del dettaglio.
- Il modo 78 ha verificato l’avvio di CD5A, il posacenere, la pianta dei posti e il primo vagone. I modi 7, 10 e 20 sono passati sulla stessa build in `%TEMP%/blackdahlia-tests-1702748122684036bec89ffc80ce846b`. Il modo 79 ha verificato il baule e le lettere, e i modi 34 e 39 sono passati. Log in `%TEMP%/blackdahlia-tests-bf4f2adb300845a3928adce84f8098f7`.
- Il modo 76 ha verificato i due argomenti e i 5471 fotogrammi di CIN414B. Il primo timeout di 630 secondi ha incluso questi filmati. La ripetizione con 790 secondi è in `%TEMP%/blackdahlia-tests-dbaed0be914646d394ccdecfb311eca6`. La prova integrata della base aerea va confermata con il modo 77.
- Il comando 999 torna al chiamante quando chiude una mappa, mentre il ramo con EXIT_SAVE=0 termina la partita. Il problema della mappa era riproducibile anche sulla build precedente alla camera delle rune. La build corretta ha riaperto il percorso di Merylo dalla mappa. I log della prova fotografica sono in `%TEMP%/blackdahlia-tests-09839f7acc2c43c897685ab4c647312e`.
- Per riprendere da T03, partire da N1 a `0x1422`. Il filo si prende a `0x1742` con il flag 138. La valigia è in T03N2 a `0x1ce3`. I segnali a tempo a partire da `0x211a` e il comando 59 a `0x23b8` richiedono ancora sviluppo. Verificare anche la resa 3D di P2 e il percorso continuo fino al finale.

- La build Release x64 `scummvm-e11-bf2f7194260a4ef581baa5e362722972.exe` ha superato rilevamento, modo 7 e modo 80. Il modo 80 ha attraversato le sei carrozze e ha raggiunto T03/N1 con il filmato originale. I modi 79 e 77 della stessa build usano il log in `%TEMP%/blackdahlia-tests-64b5e59aca634ec2b413b3f5fe90f42a`.
- Log delle verifiche collegate alla correzione di 999: modi 26, 30 e 50 in `%TEMP%/blackdahlia-tests-09839f7acc2c43c897685ab4c647312e`, modi 13 e 19 in `%TEMP%/blackdahlia-tests-b8cc1cdcfda242569ff1a078bb6cd298`, modo 69 in `%TEMP%/blackdahlia-tests-3050e9c5bd984a018abea1ea94a92a87` e modi 7, 12 e 20 in `%TEMP%/blackdahlia-tests-8509cf234b5144c699c24383275c8f5c`. Alcuni filmati sono ancora in riproduzione al momento del checkpoint.

- Verifiche concluse sulla build pubblicata: 26 ha aperto la mappa, completato l’identificazione della fotografia con Merylo e verificato il ramo di Louie. I modi 30 e 50 hanno verificato le mappe di CD2 e CD3. Il modo 69 ha riprodotto il filmato di sconfitta e verificato la fine della partita in E05. Anche la prova isolata del baule 79 si è conclusa. Rileggere i log di 76, 77, 13 e 19 alla ripresa per registrare i risultati delle sequenze ancora in corso.

- Ultima verifica del checkpoint: superati anche il modo 76 con l’arrivo alla base aerea, i modi 13 e 19 per le prime mappe e i modi 12 e 20 per documenti e salvataggi. Nel modo 77 CIN416A è concluso e il log conferma E16/N1. Il percorso fino alle lettere e all’ingresso in T01 è ancora in collaudo nello stesso log.

## Ripresa dall’ufficio vuoto del conduttore

- Il modo 77 della build precedente si è concluso con Jennings, il baule P52, le lettere e l’ingresso in T01/N1A. Log in `%TEMP%/blackdahlia-tests-64b5e59aca634ec2b413b3f5fe90f42a`.
- T03 apre la pianta del treno e consente di prendere lo spago dopo CO5T2IB. T02 riprende la scelta sulle cabine dopo la risposta digitata. La valigia avvia le due attese originali con esiti distinti. Il salvataggio versione 8 conserva durata residua e fase.
- Build Windows Release x64 `scummvm-train-81429a4623e8455aba427e26db23c133.exe`, rilevamento, modi 7 e 20 e avvio da salvataggio superati. Log in `%TEMP%/blackdahlia-tests-77d21e7229054e5bbbef901739354e70`. Il modo 81 ha verificato la pianta, il blocco iniziale dello spago e della lista e la risposta su Collins. Log in `%TEMP%/blackdahlia-tests-75a0a11cd0ce445bbf4f105bfc4092c5`. Il modo 82 ha preso lo spago, legato la valigia, ricaricato il timer e raggiunto T02/N3. Log in `%TEMP%/blackdahlia-tests-6cfc283d9aa94aae96354cf36ce7c5b4`.
- Anche il modo 83 ha superato la caduta, il secondo tentativo e la sconfitta dopo SC5T3B, CIN5T1C e T03LOSE, nello stesso percorso dei log del modo 82. I modi 18 e 23, sulla build precedente alla lettura del vincolo di scena dell'inventario, hanno verificato entrambi i telefoni. Log in `%TEMP%/blackdahlia-tests-4ad0465bddf0409cbefb94aa72ec123e`. I modi 12 e 34 sono passati sulla build pubblicata con log in `%TEMP%/blackdahlia-tests-e44dd38cb78948a58097f10e180cbf38`.
- Riprendere da T02/N3 a `0x2446`. La scrivania a `0x259e` porta al cassetto animato a `0x271e` e alle tre pagine delle cabine a `0x27b6`. In T03 il comando 59 a `0x23b8` apre la cassa. Il dispatch Windows a `0x4079db` conduce a `0x42db04`. Il risultato della cassa usa il flag 247.

## Ripresa dalla cabina di Winslow

- Il modo 84 ha verificato il rientro nell'ufficio vuoto, l'apertura della scrivania e del cassetto, le tre pagine in entrambe le direzioni, il flag `t02_room_assign` e il ritorno nel corridoio. Build Windows Release x64 `scummvm-train-8c062d3c21844621b2762c2ad99fcf28.exe`, con rilevamento riuscito. Log in `%TEMP%/blackdahlia-tests-315a43e85a474177acc2787c95eb9879`.
- Riprendere da T04D/N1 e N2. La porta 7 di N1 a `0x149e` chiama `winslow_door`. Il ramo con il registro consultato riproduce JP5T4B e prosegue in T05. Il ramo di sconfitta delle altre porte conta le aperture con 251–253. Resta P59, richiesto insieme a CIN5T5A per il passaggio da T01 a CD5B.

## Ripresa dopo i fogli di Winslow

- Build Windows Release x64 `scummvm-train-24af73e0d0f34decb7080b8e107f55c5.exe`, rilevamento riuscito. Il modo 85 ha verificato la porta, entrambi i fogli e il ritorno a T04D/N2 dopo i 1942 fotogrammi di CIN5T5A. Log in `%TEMP%/blackdahlia-tests-f3dde68f9151417e982214a06c877088`. Il modo 86 ha verificato gli avvisi, CIN5T4B, CIN5T1C e T03LOSE alla quarta apertura. Log in `%TEMP%/blackdahlia-tests-5b2484b8abe34b24abc80c2eb3e89aa3`. I modi 84 e 7 sono passati in `%TEMP%/blackdahlia-tests-6c37f413ef994f89a95bc19ae276f406`, e i modi 34 e 39 in `%TEMP%/blackdahlia-tests-2e6d649773e04851bd92c24e27c80ec4`.
- Dopo CIN5T5A, T02 si riapre dal primo corridoio. La scelta su Collins a `0x1c14` riproduce CO5T2IF e sblocca la lista in T03/N1. Il comando 59 in T03 resta da implementare. T01 sceglie il nodo a `0x25dd` quando CIN5T5A e il flag 247 sono entrambi veri.

## Ripresa da P59 e L01

- Modo 87 superato. CO5T2IF abilita la lista dei bagagli. Il percorso torna da T02 a T03/N3, attraversa N2, apre il dettaglio di N1 e registra `baggage_chart2`. Log in `%TEMP%/blackdahlia-tests-94940892bdae48b2ab2ec85f1c9353d6`.
- `tools/trace-p59.py` verifica sull'eseguibile italiano i sedici clic logici fino al gestore del flag di soluzione a `0x430c6a`. Richiede `pefile` e `unicorn` e riceve il PE come argomento. Riprendere dal comando AGES 59 nella cassa a `0x23b8` di T03. Collegare la logica della cassa alle maschere BBM, ai pezzi, al cursore e al rendering. La prova emulata verifica le transizioni dei clic con grafica e audio sostituiti.
- Il modo 89 ha verificato il telefono L01 con Polizia e ABC Trasporti e i flag 64 e 62. Il test predispone RC5L2IC2 per il secondo argomento. Log in `%TEMP%/blackdahlia-tests-252682b688cb42819dfc68f957e9d933`. Il modo 90 ha verificato le mappe del treno e di Los Angeles, i blocchi e la restituzione di WMAP11. Build Windows Release x64 `scummvm-train-70d9b5064f2c4e71a07a25983853ffce.exe`, con rilevamento, modo 7 e modo 20 superati. Log dei modi 90 e 7 in `%TEMP%/blackdahlia-tests-8eb5d8ce9c7a48ef93aec44de5f79ef3` e modo 20 in `%TEMP%/blackdahlia-tests-01137dd2bd794fd89c3baef66fb9efb9`.
- Il modo 88 in `%TEMP%/blackdahlia-tests-41dc9a85c5884acab809e4a9cb3b9518` ha predisposto 247 e verificato T01/N2C, la camminata, i tre argomenti di Alice, AC5T1PA, CD5B e L01/N1. Il log si è chiuso dopo i tre segmenti di CIN5T1B2.
- In L01, proseguire dalla mappa a L02. L'ingresso di L02 a `0x1f4b` porta al panorama `0x1fd8`. Il bidone a `0x2138` consegna l'oggetto 141 e apre la spedizione. L'originale passa a `0x21a6` per la spedizione e a `0x247b` per la ricezione. Restano il collaudo continuo attraverso P59, le diramazioni di Los Angeles e il finale.
- Sulla build pubblicata sono passati anche il modo 8 per proiezione, limiti verticali, puntatore e interazioni, il modo 19 per la seconda mappa, i modi 30 e 50 per CD2 e CD3, e i modi 34, 39 e 81. Log in `%TEMP%/blackdahlia-tests-35d8c523988a45d6ade99f410244668b`, `%TEMP%/blackdahlia-tests-912963e6d6334e4db69813588d6eff13`, `%TEMP%/blackdahlia-tests-d455549cec00407c8842f7f4d0635d71`, `%TEMP%/blackdahlia-tests-b62ee29b59b94957b0fd91fa08c1c46d` e `%TEMP%/blackdahlia-tests-1c0c282f2c7547e1ba35edb8e88318a6`.
- Anche i modi 13 e 46 si sono chiusi correttamente sulla build pubblicata. Il modo 13 ha verificato la prima mappa e i dialoghi fino allo sblocco di C06A. Il modo 46 ha selezionato con il mouse la querela di Finster nel dialogo di Merylo e ha sbloccato l'album. Log in `%TEMP%/blackdahlia-tests-af243b80319743739b95f3307ae99e27` e `%TEMP%/blackdahlia-tests-f975a8ead510416985d63b6248b1976d`.

## Cassa di Winslow e spedizione di Los Angeles

- Il comando AGES 59 apre P59 da T03/N3. Il motore carica i tre sfondi, gli sprite, i suoni e le maschere del pacchetto originale. La soluzione imposta il flag 247 e riprende lo script dopo l'enigma. Il modo 92 ha verificato il percorso dei 19 clic e JP5T3E. La prova sul PE italiano raggiunge lo stesso gestore di soluzione. Restano il confronto visivo, le varianti dei movimenti e il percorso continuo dal registro del conduttore al treno.
- Il modo 91 ha completato L02 con spedizione espresso, rifiuto prima della consegna, progressione WMAP11, registro di ricezione e ritorno all'esterno. Il caricamento dei filmati SSK con un primo fotogramma non allineato viene corretto in memoria. I dati del gioco restano in sola lettura.
- Build Windows Release x64 e rilevamento riusciti. I modi 7, 91 e 92 si sono chiusi correttamente. Log in %TEMP%/blackdahlia-tests-d5e9ef07029a4aac83d535810008f058 e %TEMP%/blackdahlia-tests-caa1fc39dae24dd19e9a68a407d58fa6. Il modo 93 ha già usato 247 per entrare in T01/N2C ed è in riproduzione. Modi 12, 26 e 46 passati in %TEMP%/blackdahlia-tests-1d8e10ae8f6744edb61b5e8fd691e02c per fascicolo, documenti e selezione degli argomenti con Merylo.
- Riprendere da L03/N1 a 0x10c0. La scrivania e il promemoria sono dettagli a 0x1208 e 0x13c3. Il terzo cassetto a 0x1f26 porta al fascicolo giusto con la settima cartella, a 0x2082. La chiusura del fascicolo abilita L04 con il flag 63. Il comando 61 conta le selezioni nelle cartelle e ha un ramo di aiuto con il flag 366.

## Ripresa da L08 e CD6

- Il modo 93 si è chiuso dopo Alice, CD5B e L01. Ha ottenuto il flag 247 dalla cassa. Ha predisposto i filmati precedenti della cabina, già verificati con il modo 85. Log in `%TEMP%/blackdahlia-tests-caa1fc39dae24dd19e9a68a407d58fa6`.
- L03 apre scrivania, promemoria, tre cassetti e fascicolo. Il modo 94 ha riprodotto il suggerimento alla quindicesima cartella e ha abilitato L04 dopo le due pagine corrette. Log in `%TEMP%/blackdahlia-tests-329ff87c7d25419cafeed1946218e9d9`. Il contatore del suggerimento si azzera al caricamento e all'avvio di una nuova partita.
- I panorami giocabili ora abilitano gli eventi di L03, L05, L06, L07 e L08. Il modo 98 ha verificato la seconda mappa di Los Angeles e WMAP12. Il modo 99 ha verificato il ritiro del lasciapassare 147 dopo due viaggi e lo sblocco di L16. Build Windows Release x64 `scummvm-warehouse-ce3e3b601cfc4c9f8568c7c87823ec8f.exe`, con riconoscimento del gioco e modi 7, 20, 98 e 99 superati. Log in `%TEMP%/blackdahlia-tests-34d239be8f5146699a722726033b8e35`.
- Gli incontri della polizia, del museo e di Lizzie continuano nei modi 95, 96 e 97. Consultare i log in `%TEMP%/blackdahlia-tests-f1240ceb82fb40658a213d55c7100545`, `%TEMP%/blackdahlia-tests-2f66fac335344c3d9c602392cca49b2d` e `%TEMP%/blackdahlia-tests-258f41fa6d554b2ebc41bd9f4be462c9`. Le regressioni delle mappe e dei dettagli sono in `%TEMP%/blackdahlia-tests-5bab89783fd64b20b68c695d9768ddeb` e `%TEMP%/blackdahlia-tests-3bd0d30864044260ba6d5c5dac973919`.
- Riprendere dai colloqui L08/N2 a `0x273a` e N3 a `0x28a2`. Verificare insieme il menu iniziale di Maxwell, il trasferimento dopo CIN608C e il ritorno di Alice a N1. L09 apre gli incontri nel vicolo e passa a L10. Nei capitoli successivi restano da implementare i relativi ambienti, enigmi e il finale. Nessuna prova continua dall'apertura al finale è stata conclusa.

- Il modo 96 ha verificato Underhill, guardaroba, cassettiera, lettera e tovagliolo. Il modo 94 ha superato anche il ritorno al panorama sul checkpoint pubblicato, con log in `%TEMP%/blackdahlia-tests-d3bf89292cb24d30bc3d14f638bf6d5b`. I modi 13, 19, 30, 50, 34 e 39 si sono chiusi correttamente. Sulla build pubblicata sono passati i modi 12 e 26, con log in `%TEMP%/blackdahlia-tests-76c07b4c0cc244b99235cbbf87a11f67`.
- Il modo 100 aggiunge la prova dei colloqui di L08 dopo JP612B. Build Windows Release x64 `scummvm-warehouse-90879202d1c04178a3bab2f7e10e1add.exe`, con riconoscimento del gioco e modo 7 superati. Il modo 100 ha raggiunto N2 dopo CIN608B. Log in `%TEMP%/blackdahlia-tests-74cac686045746558d27020e52fbbf46`. Rifare il percorso da L09 e L12 senza predisporre JP612B quando sarà disponibile.

- Verifica di fine sessione: il modo 95 ha concluso la visita di L04 e i due colloqui di Maxwell con il ritorno a L01. Il modo 97 ha completato Ike, Lizzie, CD6A e L08/N1. Il modo 46 ha nuovamente selezionato con il mouse la querela di Finster. I tre log citati sopra terminano con chiusura regolare.
- Il modo 100 ha completato entrambi i filmati di Maxwell in N2, SM608IA e SM608IB. La prova continua con CIN608C e Alice. Alla ripresa, verificare la chiusura del log del modo 100 e ripartire da L09/N1 a 0x1c59. Il gestore di Ike a 0x21fb apre i menu annidati. I rami che usano il comando 0x3b per l'evento 10 e i trasferimenti verso le camere L10, L11 e L12 richiedono collaudo.

## Ripresa dalla stazione del CD6

- Nel modo 100, i due argomenti di Maxwell e CIN608C portano al panorama di Alice con colonna 715 e riga 106. Il primo collaudo ha riprodotto anche AC608IA. Il test conservava un riferimento alla destinazione precedente e ora lo azzera prima di verificare il ritorno. Il nuovo modo 100 è in collaudo.
- Il modo 101 ha verificato il rifiuto di Ike, i menu annidati, la camminata nel vicolo e l'arrivo a L10/N1. Il modo 102 ha verificato il filmato di L10 che abilita l'apertura della finestra, gli inserti BBM, la scala antincendio, le quattro viste fisse e la chiave 145. Log in %TEMP%/blackdahlia-tests-2cfae54157c142688ee7a3720c1457c8 e %TEMP%/blackdahlia-tests-722596e7910b431c91f3a98d765fa61b.
- Il modo 103 ha verificato l'ingresso nella stazione, il blocco quando manca la chiave, un armadietto sbagliato, il numero 37, la lettera e la ricevuta 144 che abilita L15. Build Windows Release x64, rilevamento e modo 7 riusciti. Log in %TEMP%/blackdahlia-tests-086a3b0fada94ebcb6acd9c7a2da4fff.
- Riprendere da L15/N1 a 0x11cd. La terza scelta di Wellington consegna il bastone 135. In L16 la requisizione a 0x1840 sblocca il secondo argomento di Alice e la destinazione L17. Restano da verificare la resa della finestra rispetto all'originale e il percorso continuo da L08 a L15.

## Ripresa dall'osservatorio di L17

- Il modo 100 si è chiuso dopo entrambi gli argomenti di Maxwell, CIN608C, il colloquio di Alice e il ritorno alla reception. Log in `%TEMP%/blackdahlia-tests-b56ee365608243d1aa4614a5d5a214d9`.
- I modi 104, 105 e 106 hanno verificato Wellington e l'oggetto 135, la requisizione e i due argomenti di Alice, il telegramma di L17 e l'indizio nell'urna di L18. Log in `%TEMP%/blackdahlia-tests-27e46f7a772640caa121b5f530e9d780`, `%TEMP%/blackdahlia-tests-eebd907712ac4c50ab97355e8f93e100` e `%TEMP%/blackdahlia-tests-f2ae111f66da4d03bce3cf59d6fb92a0`.
- In P67, il PE italiano apre il bastone da `0x408b4e` attraverso `0x430df4`. La tabella a `0x4996e0` posiziona sei strati Smacker. Da `0x431270` il trascinamento verticale usa una soglia di dieci pixel. Il confronto a `0x4313a6` usa il quarto anello come riferimento e `0x4315e1` imposta il flag 248. Il modo 107 ha risolto P67 dopo una rotazione globale diversa da zero, raccolto la mappa nella vista INV35 e verificato il salvataggio. Il modo 20 ha verificato il ripristino e l'avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-02a89a2ea23747c38b55013d29932407`.
- I modi 8, 9, 10, 20 e 28 si sono chiusi correttamente sulla build del checkpoint precedente. Coprono proiezione, apertura, aree interattive, camera ripristinata e due cicli Smacker. Log in `%TEMP%/blackdahlia-tests-a8fc958aba604bbea737dda7a2c8b1fc`.
- La build Windows Release x64 `scummvm-cd6-ff905eb74e614e9ca27e94aa5d0a44f3.exe` ha superato rilevamento, modo 7 e prova del cursore in finestra OpenGL. Il test usa il puntatore Windows e confronta i pixel nella zona di partenza e in quella di arrivo. Ha aperto rapporto e cartolina, verificato il movimento su entrambi e il ritorno al fascicolo. Log in `%TEMP%/blackdahlia-live-cursor-lt7h_p0j`. L'attesa audio del telefono, l'attesa nei trasferimenti a schermo statico e l'anteprima diagnostica dei dettagli aggiornano ora lo schermo anche in assenza di cambiamenti all'immagine.
- Riprendere da L17/N2. La mappa dentro il bastone ha l'oggetto 149 e il segnale di utilizzo di `L17_wall_map` richiama P70. Il dispatcher italiano chiama `0x43240c` per P70 e `0x4326f4` per P73. In L17, gli eventi `0x223b` e `0x227f` chiamano P73 in due modalità per il flag 250. Quest'ultimo abilita `DW617A`, `CIN617B` e il trasferimento CD6B. Da verificare la composizione della lente e i comandi originali del telescopio.
- Il modo 12 sulla stessa build ha verificato il rapporto, la cartolina, i dialoghi annidati e gli sblocchi. Log in `%TEMP%/blackdahlia-tests-3338d0a366254136abe37087e40f7cc1`. La prova del mouse è riuscita anche nella build portatile in `D:/ScummVM-BlackDahlia-Build/2026-12-05`. Log in `%TEMP%/blackdahlia-live-cursor-5994m230`.

- Il comando AGES 70 applica la mappa portatile 149 a `L17_wall_map`. Il modo 108 apre e applica due volte la lente, verifica i pixel risultanti al centro e presso entrambi gli angoli e conclude il dettaglio secondo lo script. Build Windows Release x64, rilevamento e modi 7, 34 e 39 superati. Log in `%TEMP%/blackdahlia-tests-7e0bd8cccc8b46a3bc3978db5d8e96fd`.
- Nel PE italiano SHA256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`, `0x432643` assegna il peso 151 al pixel della lente e `0x484f20` combina il colore a sei bit con peso 105 per il pixel della mappa. I quattro bit alti dei tre canali indicizzano i 4096 byte da `0x300` nella tabella RTP. I primi 768 byte coincidono con la palette di L17Z12 ridotta a sei bit.
- Riprendere da P73. `0x432711` apre i due quadranti, `0x43355e` salva le coordinate in forma intera con segno e `0x4336ab` apre l'oculare. La tabella a `0x499918` contiene quattro coppie di coordinate. Il rilascio del mouse con la prima coppia passa da `0x433bb3` a `0x433add`, che imposta il flag AGES 250. Le altre tre coppie selezionano filmati alternativi.

## Ripresa dalla casa di L20

- P73 ora apre i due quadranti dall'evento L17/N2 `0x223b`. Il motore legge le cifre, i due segni, le 54 immagini per rotella e il suono dalle risorse P73. I BBM con larghezza dispari usano righe allineate a due byte. Il modo 109 verifica l'inversione ai limiti, la soluzione ottenuta dai comandi e il ripristino di entrambe le posizioni. Il salvataggio v10 conserva le posizioni e legge anche i formati v1–v9.
- L'evento `0x227f` apre l'oculare dopo JP617A. La vista usa il campionamento del paesaggio e la maschera di luce originale P73_SPOT con P73_LAND.LTB. Il modo 110 ha verificato il rifiuto di una posizione senza bersaglio, l'impostazione di 250 al bersaglio e la riproduzione di DW617A e CIN617B. Restano il confronto visivo con le scale originali e il collaudo con mouse e con i filmati d'esito alternativo. Build Windows Release x64 `scummvm-cd6-110127363d734c509e131de8f1fd2b9d.exe`, rilevamento e modi 7, 20 e 109 riusciti. Log in `%TEMP%/blackdahlia-tests-d7262da4b8e14faebda956fc9bab8c3f`. I modi 107 e 108 della stessa build sono riusciti in `%TEMP%/blackdahlia-tests-6f661be2586949a3ba87d2e5d9235054`.
- In L20, l'ingresso riproduce L20W1 e raggiunge N1 a `0x0ed4`. Il ritratto a `0x0ee2` apre il dettaglio a `0x1559`, con il retro in `L20Z1A.PCX`. Dopo CIN620A, lo script avvia L20AMBI, l'ACTIVE di `fire_timer` a `0x1014` e passa a N2. Il timer contiene un'attesa di 120 secondi e porta a CIN620B, L20LOSE e fine partita. Gli armadietti sono `0x116b`, `0x12b8` e `0x1405` e usano i flag 341–349. La chiave a `0x1c74` della vista `cabinet3` chiude il percorso con CIN620C e CIN620C2 prima di L21.
- In L21 il puzzle dell'orologio è il comando 76 all'evento `0x0982`. Il PE italiano passa da `0x407a40` a `0x434220` e verifica i valori 23 e 11 a `0x434a82` e `0x434a8c`. In L22, `window_of_opportunity` richiama il comando **77** a `0x0ef3`. Il dispatcher `0x407a56` installa il gestore `0x434f10`. Lo script inoltra `shoot_dahlia` a `win_the_game` a `0x0fca` e gli altri esiti a `lose_the_game` a `0x1015`. Restano da implementare il funzionamento dei due enigmi e il collaudo delle condizioni finali.
- Il modo 110 ha concluso i due segmenti IAVF di CIN619A, i 45 fotogrammi di L20W1 e il trasferimento CD6B fino a L20/N1. Il log termina con chiusura regolare.
- La build portatile del commit `9d293b4` è in `D:/ScummVM-BlackDahlia-Build/9d293b4`. La prova del puntatore è riuscita sia in OpenGL sia in SDL Surface sul fascicolo, sul rapporto, sulla cartolina e al ritorno dai dettagli. Log in `%TEMP%/blackdahlia-live-cursor-ab8whe6x` e `%TEMP%/blackdahlia-live-cursor-k_fk90d2`.
- P76 usa `P76_MIN.SMK`, `P76_HOUR.SMK`, `P76_DOOR.SMK`, `P76_NOTE.PCX` e tre campioni nel pacchetto di P6A. P77 usa `P6B/PUZZLE/P77/CIN622B.SSK` (circa 339 secondi) e `CROSHAIR.BBM`. Il PE confronta i fotogrammi 4904 e 4905 a `0x435227` e `0x43530a`. Invia uno dei tre segnali del clic a `0x435393` oppure `times_up` a `0x435468`. I filmati di sconfitta CIN6D6B, CIN6D6C, CIN6D6E e CIN6D7A sono tutti presenti in P6B. Conservare il collaudo del timeout e dei due bersagli distinti quando si implementa il gestore.
- Sullo stesso eseguibile sono stati avviati i modi 46 e 26 per Merylo e il modo 52 per Sullivan. I log sono in `%TEMP%/blackdahlia-tests-72d4af3ae85d4ebc849a376caa7ceedc` e `%TEMP%/blackdahlia-tests-935777e59f864d058093bbee9ce1faf2`. Verificare la chiusura dei log se la sessione si interrompe durante i filmati.
- Il modo 46 sulla build 9d293b4 si è concluso regolarmente selezionando con il mouse la querela nel colloquio di Merylo e sbloccando l'album.
- Anche i modi 26 e 52 sulla build 9d293b4 si sono chiusi regolarmente. Il modo 26 ha identificato la fotografia con Merylo e verificato il ramo di Louie. Il modo 52 ha completato le due risposte di Sullivan e sbloccato C31A.

## Incendio nella casa di L20

- Il ritratto apre L20Z1, mostra il retro L20Z1A e rientra nello script. Il ramo resume riproduce CIN620A, attiva L20AMBI e programma il blocco AGES `fire_timer`. L'attesa a `0x101d` vale 1200 decimi di secondo. Il salvataggio v11 conserva il tempo rimasto e legge anche v1–v10. Il ramo di sconfitta usa CIN620B, interrompe musica e ambiente, riproduce L20LOSE e torna al menu.
- Build Windows Release x64 `scummvm-l20-5a6dd3a3270e4bf6846c25b3fc777a15.exe`. Rilevamento, modi 7, 20 e 111 in `%TEMP%/blackdahlia-tests-ea2381c1b9b240c79d44fab1d585ca4a`. Il modo 112 ha aperto i primi due armadietti, trovato la chiave nel ramo successivo, riprodotto CIN620C e CIN620C2 ed è entrato in L21/N1. Log in `%TEMP%/blackdahlia-tests-be01592dca6240d19767499e7957daaa`. Modi 34, 39, 107 e 109 superati in `%TEMP%/blackdahlia-tests-4483f041b7d34ea8beb8f0870ff5eedf`.
- Restano il collaudo con il mouse durante i due minuti reali e le combinazioni alternative degli armadietti e dei loro documenti. Riprendere dall'orologio P76 di L21 a `0x0963`, poi dal finale P77 di L22. Il traguardo richiede ancora una partita continua dall'apertura ai titoli di coda.
- Il caricamento da normale avvio con `-x76` ha ripreso L20/N2, atteso la scadenza reale, riprodotto CIN620B e L20LOSE e restituito il controllo al menu. La prova ha misurato 156 secondi complessivi, inclusi i due filmati. Log in `%TEMP%/blackdahlia-fire-live-1335ec5e9d47459b895d427d3feb0b8f/fire.log`.
- La build portatile con L20 è in `D:/ScummVM-BlackDahlia-Build/99a798f`. Il rilevamento dalla cartella originale è riuscito.
- `tools/test-engine.ps1` ripete la prova con il tempo reale dopo il modo 111. Ripetizione conclusa in `%TEMP%/blackdahlia-tests-5138693077eb4fd98bdeff87b5a00ac4`.
- Nel pacchetto di P76, sfondo e nota sono 600×450, le due lancette Smacker hanno 24 fotogrammi a 144×144 e lo sportello ha 89 fotogrammi a 128×220. Nel PE italiano i confronti a `0x434a82` e `0x434a8c` verificano i due indici prima del ramo `0x4347ee`. Ricavare i centri e gli intervalli del trascinamento dalla tabella a `0x499938`.
- Il gestore P76 a `0x434bcf` sottrae le coordinate del centro, converte l'angolo del mouse in gradi e normalizza la differenza in −180…180. Un cambiamento inferiore a −8° avanza la lancetta e uno superiore a +8° la arretra. Gli indici scorrono da 1 a 24 e ritornano al limite opposto. Verificare quando viene aggiornato l'angolo di riferimento e la sequenza di apertura dello sportello prima di impostare il flag 251.

## L21 e accesso al finale

- Il comando AGES 76 apre P76 nel blocco `cuckoo_puzzle`. Il PE italiano imposta le lancette a 1 e 19 a `0x434463` e `0x43446a`. La transizione dei minuti da 24 a 1 con l'ora dispari fa partire lo sportello a `0x434d20`. La verifica richiede gli indici 23 e 11 durante l'animazione dello sportello e il rilascio del comando. Il motore usa le risorse originali per lancette, sportello, nota e tre suoni.
- Il modo 113 ha verificato anche che gli indici corretti con sportello chiuso non bastano. Ha impostato 251, riprodotto CIN621A e CIN622A1 e raggiunto L22/N1. Build Windows Release x64 `scummvm-l20-e49c2ce3e66e48f1bc898d0d5bfc4cb4.exe`, con riconoscimento automatico e modi 7 e 113 superati in `%TEMP%/blackdahlia-tests-e0bef537568d4c0f9ef1d66260fe0525`.

## Incontro finale di L22

- Il blocco `window_of_opportunity` esegue il comando 77. Il motore avvia CIN622B e attiva CROSHAIR al fotogramma 4905. Le aree di Winslow e della Dalia seguono le coordinate del PE italiano a `0x434f8e`. I quattro esiti vengono inviati allo script AGES e riproducono i filmati originali di sconfitta o la sequenza di vittoria CIN623.
- Build Windows Release x64 `scummvm-l20-b002ddf749b4457fabaf6c463007425a.exe`. Rilevamento e modi 7, 114, 115, 116 e 117 riusciti con esito simulato alla fine di CIN622B. Log in `%TEMP%/blackdahlia-tests-fe593e1047ea4154a24cfc1c4b319d65`, `%TEMP%/blackdahlia-tests-212f1e8d02174cc494440ab11bb9cf77`, `%TEMP%/blackdahlia-tests-3d8ca1868ecf453b953a31f819f161ca` e `%TEMP%/blackdahlia-tests-0b690840584f41aa98b8eabbb96b52f2`.
- Restano la verifica con il mouse durante una partita normale e il collaudo continuo dall'apertura. Riprendere anche dalla ricomposizione del telegramma P68, oggetto 148, flag 249.
- Il modo 118 sulla stessa build ha raggiunto il fotogramma 4905 con il tempo reale della sequenza e ha riprodotto CIN623 fino alla chiusura del test. Log in `%TEMP%/blackdahlia-tests-26e742d4f529433b98cae3b5edced32f`. Il bersaglio del test viene selezionato dal diagnostico.

## Verifica del puntatore nel fascicolo di Finster

- La build portatile `D:/ScummVM-BlackDahlia-Build/76c57bd` include l'aggiornamento del puntatore sulle schermate statiche. Il modo 67 ha verificato il movimento visibile sopra il rapporto e la cartolina, nei due dettagli e dopo il ritorno al fascicolo. La prova è riuscita con OpenGL e SDL Surface sia in finestra sia a schermo intero.
- La regressione cattura i pixel del fotogramma OpenGL a schermo intero tramite DXGI. GDI restituiva l'immagine di avvio in quella modalità. Log in `%TEMP%/blackdahlia-live-cursor-c5jtuj67`, `%TEMP%/blackdahlia-live-cursor-qg5rryvu`, `%TEMP%/blackdahlia-live-cursor-1t_a09v9` e `%TEMP%/blackdahlia-live-cursor-iyvwzubf`. Il modo 12 e il rilevamento sono passati in `%TEMP%/blackdahlia-tests-5784ee6e96964449bd739de454d989a5`.

## Ricomposizione del telegramma P68

- L'oggetto 148 apre P68 dall'inventario. I 22 BBM di `PUZZLE.PL` usano righe allineate a due byte e trasparenza 255. Il motore disegna il tavolo di 800×600, mostra un'area scorrevole di 500×450 e porta in primo piano il frammento afferrato per un pixel opaco. Il salvataggio v12 conserva posizioni e ordine dei frammenti e legge anche v1–v11.
- Nel PE italiano SHA256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43` il gestore è a `0x4316bc`. Le tabelle da `0x499718`, `0x4997c8` e `0x499820` contengono posizioni iniziali, ordine e distanze. I confronti da `0x431fa6` verificano le distanze con tolleranza inclusiva di 10 pixel per asse, separatamente per due gruppi di 11. L'esito a `0x432332` imposta 249. Il blocco `inv48` a `0x2735` di INVENTOR.AEX gestisce la voce e i due PCX.
- Build Windows Release x64 `scummvm-l20-bd57475697ff4f2da425ed182a5df9c1.exe`, rilevamento, modi 7, 119 e 20 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-536866df513a49c995907ee7f3057396`. La prova 119 verifica i limiti di scorrimento, la disposizione incompleta dopo il ripristino, il limite della tolleranza e le due facce. La prova con mouse Windows è partita da L17, ha aperto il telegramma dall'inventario, spostato un frammento e verificato la conservazione della disposizione alla riapertura. Log in `%TEMP%/blackdahlia-live-cursor-y4wxnsjd`.
- Restano il confronto cromatico e geometrico con l'eseguibile originale e la soluzione completa col mouse. Riprendere dal percorso iniziale C01A → C02A → CD1B per verificare la prima consegna sulla mappa senza impostare artificialmente 100, 102, 105 o JP102PH.
- I modi 34, 39 e 107 hanno superato le regressioni dei dettagli e della persistenza sulla build di P68. Log in `%TEMP%/blackdahlia-tests-e2a7954faaf44dd98f51d9aa88653b46`.
- La build portatile `D:/ScummVM-BlackDahlia-Build/bb5c8cf` ha rilevato i dati originali. L'avvio della build v12 da un salvataggio v11 ha ripristinato C02A/N1 con il puntatore. Log in `%TEMP%/blackdahlia-v11-compat-d0fce9c2179f482480e8decd26dae3a3`.

## Continuazione del cassetto P0

- Il modo 16 ora prende la pistola attraverso l'evento del panorama e riprende la chiamata AGES fino al filmato JP102B. Apre la lista nel cassetto, la richiude e torna al chiamante con il flag 100 impostato. Build Windows Release x64, rilevamento e prova riusciti in `%TEMP%/blackdahlia-tests-3bd958aee3f842f089542a17f7698e27`.

## Percorso continuo fino a CD1B

- Il modo 120 riproduce l'apertura originale e attraversa C02A, il fascicolo di Sullivan, l'album di Merylo, Finster e i due colloqui nel deposito. Il rientro nel panorama N2 del deposito rende disponibile la mappa. Il ritorno da Sullivan imposta 105 e la scelta dell'ufficio presenta la nota e trasferisce a C09B. I flag 100, 102, 105 e la scena JP102PH sono ottenuti attraverso i gestori AGES durante la prova.
- Build Windows Release x64, rilevamento e modi 16 e 120 superati in `%TEMP%/blackdahlia-tests-3bd958aee3f842f089542a17f7698e27`. Il percorso usa scelte e coordinate diagnostiche per i clic e tutte le sequenze originali a velocità normale. Riprendere da C09B/N1 e collegare le visite in biblioteca, il sacco di rune, i trasferimenti di WMAP2 e la catena fino a Louie.

## Menu e schermate originali

- Il menu riproduce `MAINMENU.SMK` e sovrappone i sei BBM originali durante il passaggio del mouse. Le coordinate relative provengono dalla tabella a `0x496378` del PE italiano e il dispatch originale è a `0x4024aa`. L'introduzione parte dal filmato originale. Continua ripristina in memoria la scena da cui si è tornati al menu e può aprire il salvataggio automatico all'avvio.
- Ripristina mostra `SAVE.PCX` con le miniature e le descrizioni dei salvataggi ScummVM. Opzioni usa le risorse `OPTION1.BBM` e `OPTION2.BBM` e permette di regolare il volume della musica.
- Build Windows Release x64 `scummvm-l20-a5fdb8a25c194583b05a466027a9f7e4.exe`, rilevamento e modi 7, 121, 20 e 119 riusciti in `%TEMP%/blackdahlia-tests-7f79b1768a954e068d015d7851cd273b`. Il test con mouse Windows ha aperto Opzioni, mosso il cursore del volume, caricato la partita da Ripristina, ripreso con Continua ed è uscito. Log in `%TEMP%/blackdahlia-live-cursor-l6bqju8c`.

## Inventario, taccuino e barra originali

- L'inventario legge `INVENTOR.PCX`, `INV0.BBM` e `INV1.BBM`. I nomi vengono da GAMETEXT e le anteprime disponibili da INVENTOR.AEX. Nel PE italiano, `0x40877c` carica l'inventario, `0x4088b3` e `0x4088eb` individuano Usa ed Esci, e `0x409114` gestisce l'elenco.
- Il taccuino usa `NOTEBOOK.PCX` e le due frecce originali. Nel PE italiano, `0x416009` centra il pannello e `0x4160dc` e `0x416113` posizionano le frecce. La barra del tasto destro usa da `TB0.BBM` a `TB8.BBM`, con il posizionamento di `0x41591d`. La mappa si apre dalla barra quando la scena espone l'evento AGES. Salva scrive nel primo slot libero dalla pagina originale e conserva l'inquadratura nella miniatura.
- Build Windows Release x64 `scummvm-l20-82a9a73c7d1c4e2aa00094c8b43b9a2b.exe`, rilevamento, modi 7, 121, 119 e 20 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-e9c94ef4291f48719406415e9f632986`. Con il mouse Windows sono stati verificati il taccuino, il salvataggio e ripristino dalla barra, l'apertura del telegramma dall'inventario, il trascinamento e il puntatore in entrambe le viste del fascicolo. Log in `%TEMP%/blackdahlia-live-cursor-d22ipijq`, `%TEMP%/blackdahlia-live-cursor-cpunsd_z` e `%TEMP%/blackdahlia-live-cursor-874h0dhs`.
- Il modo 13 ha verificato anche le destinazioni attive e inattive della prima mappa, il viaggio di andata e ritorno e lo sblocco di C06A con la stessa build.
- Riprendere dai caratteri originali e dalle risorse dei dialoghi. Restano Guida, le assegnazioni dei tasti, i nomi e la sovrascrittura dei salvataggi e il confronto visivo completo. La partita continua è stata verificata fino all'arrivo a C09B.

## Carattere originale del taccuino

- Il taccuino carica `CASUAL.FNT`. Il PE italiano sceglie il file a `0x415fa4`, legge la tabella delle metriche NF2T da `0x4758c0` e la bitmap GM da `0x44c594`. Il decodificatore a `0x44c420` legge il nibble basso per primo, gestisce i cambi di colore e le ripetizioni e usa l'indice di trasparenza dell'asset.
- Il motore disegna i glifi dai dati installati e usa la stessa larghezza per spezzare le righe. Build Windows Release x64 `scummvm-l20-fe648dcf38c046db8ce41dfe6f1c9946.exe`, rilevamento, modi 7, 121 e 20 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-e00badd0464e4dc0894a330d68ed2094`. La prova con il mouse ha aperto il taccuino dal salvataggio e la cattura mostra la nota con il carattere originale. Log in `%TEMP%/blackdahlia-live-cursor-_ukhy40f`. Restano il confronto della spaziatura con l'eseguibile originale e l'analisi dei pannelli dei dialoghi.
- Anche Salva e Ripristina usano `CASUAL.FNT`, selezionato dal PE a `0x40e552`. Build Windows Release x64 `scummvm-l20-ac5767e8d8da4487942f5d7575462226.exe`, rilevamento, modi 7, 121 e 20 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-a01dce9d4faf41f2aa64b1cf303eb2fa`. Il percorso Windows con mouse ha salvato una partita dalla barra e l'ha ripristinata. Log in `%TEMP%/blackdahlia-live-cursor-bh3yvday`.

## Varianti delle scelte AGES originali

- Nei 57 record di menu `0x07` dei dati italiani, 55 usano il valore di stile 1 e due usano 2. C01A ha entrambi gli stili a `0x0a0c` e `0x0e37`. La chiamata `0x18` arriva da `0x419a1a` a `0x40822a`, che sceglie la configurazione originale. Gli stili 1 e 2 usano la struttura a `0x49ed0e`, inizializzata a `0x4032f0` con lo stesso `SMALL.FNT` caricato per DBMENU a `0x4031e1`. I rami da `0x4082dd` e `0x408391` passano coordinate verticali diverse e metà larghezza schermo. La larghezza dipende dal testo a `0x45995a` e viene passata a `0x453b62`.
- Riprendere dal confronto a schermo di C01A e C03A. Verificare il posizionamento e il disegno dei due stili di scelta, incluse le immagini del ramo di stile 1 di `0x408074`, prima di sostituire la finestra provvisoria.

## Carattere, colori e frecce delle scelte originali

- I due stili dei menu AGES usano `SMALL.FNT`. Il PE centra il video di 600×300 a `0x401e31` e colloca lo stile 1 sotto il video a `0x4082ed`, con un margine di 5 pixel. Lo stile 2 parte da altezza schermo meno 20 a `0x4083a1` e risale quando serve spazio. L'originale calcola la posizione delle righe da `0x454605` e imposta l'altezza base di 14 pixel a `0x4032ff`.
- `0x402bbf` carica quattro MNARROW, associati a `0x40808f` e `0x4080db` alle estremità sotto le scelte scorrevoli dello stile 1. Il motore usa il colore trasparente 4 dei BBM e i colori riservati 248–255 di `DBMENU0.BBM`. Questi corrispondono alla palette letta nel menu del PE italiano, tenuto conto dell'espansione dai 6 bit. Lo stile senza cornice usa le risorse del gioco per testo, colore e pulsanti e restituisce il fotogramma alla chiusura.
- La prova con mouse Windows del modo 122 fa scorrere in entrambe le direzioni le quattro etichette originali di Merylo, verifica il colore e seleziona la quarta. Il modo 12 passa per i due stili durante le scelte di Sullivan e del fascicolo. Resta il confronto a schermo durante i dialoghi nell'eseguibile originale, che su questo desktop ha mostrato il menu principale senza raggiungere la scena.
- Build Windows Release x64 `scummvm-l20-cc15daa2dd8945d89e9c34c96c344a62.exe`, rilevamento, modi 7, 12, 20, 26 e 46 e avvio da salvataggio riusciti. Log in `%TEMP%/blackdahlia-tests-a7c5eb7d5a5d4a149d1040937366086c`, `%TEMP%/blackdahlia-tests-d1dcebd1df78431388e1c2c2a686e194` e, per il mouse, `%TEMP%/blackdahlia-live-cursor-bqg1kfvs`.
- Riprendere da Guida. La voce 4 della barra passa alla routine `0x40222b` il valore HELP e il suo successivo come titolo e corpo da GAMETEXT. L'assegnazione AGES a `0x418e5c` ripristina 400 quando riceve 0. I dati italiani usano inoltre 424, 438, 440 e 456. La finestra originale chiama `0x44aa60` con i tasselli DBMENU, larghezza 400 e fino a dieci righe. La routine `0x455014` seleziona i nove tasselli della cornice.

## Guida contestuale originale

- Guida usa le coppie di testo GAMETEXT e disegna la finestra dai tasselli DBMENU con `SMALL.FNT`, incluse le frecce, il cursore verticale e il pulsante di chiusura. Lo stato HELP segue le assegnazioni di AGES e le uscite tramite mappa. D02A usa WMAP5, che conserva HELP durante la selezione del rientro. D04B usa WMAP6, che lo riporta al valore generale.
- Il salvataggio v13 conserva la guida contestuale. Le versioni v1–v12 continuano a caricarsi con la guida generale fino alla successiva assegnazione AGES.
- Build Windows Release x64 `scummvm-l20-176c612397e7481ea749cc8a7ae698c6.exe`, rilevamento, modi 7, 20, 50 e 57 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-cc4a0509bedc45cd9ad75dcb6cf2b331`. La prova con mouse ha aperto e fatto scorrere la Guida generale di 33 righe dal salvataggio v12 e ha aperto il testo 424 dal salvataggio v13. Log in `%TEMP%/blackdahlia-live-cursor-1jaqts9_` e `%TEMP%/blackdahlia-live-cursor-1on28cq1`.

## Tasti della schermata Opzioni originale

- Gli otto campi di `OPTION1.BBM` accettano i tasti e li mostrano con `SMALL.FNT`. Il PE italiano crea i campi da `0x4094ac`, assegna gli identificativi 2000–2007 e scrive i tasti nel profilo originale tramite `0x409d2d`. I valori iniziali italiani sono O, I, W, N, Guida senza tasto, R, S e X. Il porting conserva le assegnazioni nella configurazione di ScummVM per la partita. Esc apre la barra e mantiene la precedenza dell'uscita AGES nei sogni.
- Build Windows Release x64 `scummvm-l20-ae0140bcc23a4207a5b738e0bd7e0bea.exe`, rilevamento, modi 7, 20, 121, 119 e 57 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-58c946bc960342a6ad4be0d93fbc07db`. Le prove Windows hanno rimappato l'inventario da I a K, verificato il nuovo tasto e la configurazione scritta, aperto la barra con Esc e completato la prova dell'inventario e del telegramma con la configurazione predefinita. Log in `%TEMP%/blackdahlia-live-cursor-y9z2g2j7` e `%TEMP%/blackdahlia-live-cursor-rqig31w_`.

## Prosecuzione del collaudo continuo a CD1B

- Il modo 120 sulla build con le scelte originali è arrivato nuovamente a C09B, dopo i 16 segmenti d'introduzione, i filmati del deposito e la nota nell'ufficio. Log in `%TEMP%/blackdahlia-tests-b6455514497f42eea17f397244fd4a3d`.
- Il modo 123 usa lo stato acquisito durante la stessa apertura. Salva all'arrivo in biblioteca e prosegue tramite i veri trasferimenti fra C09B e C02B. CD1B imposta i flag 1, 25, 27 e 30 a `0x046d`, `0x04c1`, `0x04dd` e `0x04eb`. C01A può assegnare il fascicolo mediante 101 a `0x0931`. WMAP2 avanza le tre visite dopo la risposta HS109IC a `0x04ec`, `0x0511` e `0x0536`. Il modo 124 rilegge il salvataggio dall'inizio della biblioteca per ripetere questa fase.
- Build Windows Release x64 `scummvm-l20-ed7beff7e86247edb6cb8a87c67b7dd9.exe`, rilevamento e modi 7, 21 e 22 riusciti. I modi 21 e 22 coprono il percorso predisposto nella biblioteca e le due viste del tavolo luminoso. Log in `%TEMP%/blackdahlia-tests-d3b4629e9e3c4eb4add8cc5f1751221d`. Il modo 123 ha raggiunto C09B dall'introduzione e scritto `blackdahlia.076` in `%TEMP%/blackdahlia-tests-997d46cfc67d4fce87021f1b83803de2`. Il primo tentativo si è fermato dopo il salvataggio, quando la prova non ha registrato le aree interattive della biblioteca come durante il gioco.

## Nomi nella pagina originale dei salvataggi

- Salva e Ripristina compongono le schede sulla pagina `SAVE.PCX` con `SAVE0.BBM`, `SAVE1.BBM` e `CASUAL.FNT`. La griglia segue la tabella del PE italiano a `0x496544`. Il campo di 150 × 36 pixel segue la chiamata da `0x40e4ef` alla routine testuale `0x45fa1c`, che riceve il limite di 60 caratteri. Si può scegliere una scheda, modificare il nome, confermare con Invio o annullare con Esc.
- Build Windows Release x64 `scummvm-l20-73f4421a1d21429a82e2748e5b71ffdd.exe`, rilevamento, modi 7, 20, 121 e 119 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-0e1395fc84e0475aa37f2ea28934df70`. La prova Windows con `--menu-save` ha verificato il nuovo nome nei metadati, l'annullamento senza modificare il file, la sovrascrittura nella stessa scheda e il ripristino. Log in `%TEMP%/blackdahlia-live-cursor-vaf2zyw2`.
- Le schede usano la numerazione ScummVM e si popolano dai salvataggi disponibili.

## Preset originale del tavolo luminoso

- La vista normale di P8 riconosce la sequenza originale di tastiera e carica le 61 coordinate da `P1B/PUZZLE/P8/P8.INI`, sezione START. Il PE italiano riconosce la sequenza a `0x41690d` e legge la configurazione a `0x41d8ba`. Le due viste utilizzano le stesse posizioni e il formato dei salvataggi le conserva.
- Build Windows Release x64 `scummvm-l20-3dc1fc7ddd6042b5892028034c8fac86.exe`, rilevamento, modi 7, 22 e 20 e avvio da salvataggio riusciti. Il modo 22 passa la sequenza al gestore della vista normale e verifica le coordinate applicate. Il modo 20 verifica il salvataggio delle coordinate P8. Log in `%TEMP%/blackdahlia-tests-6bf104a08b23498ba37b30373db179bc`.

## Margini e pagine del raccoglitore

- Il PE italiano a `0x40e4ef` assegna i comandi `0x10e` e `0x10f` alle fasce x=0–119 e x=590–639. Il gestore a `0x40e242` distingue la prima pagina dalle successive e tratta la fascia sinistra a x=4. Il porting abilita i clic ai margini quando esiste una pagina nella direzione scelta e usa il dorso originale di `SAVE2.BBM` per le pagine successive. L'asset `SAVE3.BBM` mostra il retro di una fotografia. Il suo impiego e la resa del cambio pagina rispetto all'eseguibile originale restano da verificare.
- Build Windows Release x64 `scummvm-l20-9b705ac7ac5f40d29d9cfe61afd45721.exe`, rilevamento, modi 7, 20 e 121 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-80343f41c254488ab2ed01a0f8ae7e8a`. La prova Windows con dieci schede ha usato entrambi i margini, confrontato l'immagine del dorso e ripetuto la sovrascrittura e il ripristino. Log in `%TEMP%/blackdahlia-live-cursor-hsyyobuc`.

## Testi dei filmati negli script AGES

- I record esterni di tipo 5 e le istruzioni `0x1b` e `0x1c` contengono a +7 il riferimento al testo del filmato o della voce. Nei dati italiani esaminati sono presenti 347 testi nei record esterni, 42 nei record `0x1b` e 5 nei `0x1c`. Alcuni testi sono vuoti perché la scena non ha una trascrizione nello script. Il motore conserva il riferimento risolto nell'azione multimediale.
- Il modo 7 verifica i 793 byte originali trasmessi dalla scelta di Helen a `0x3149` in C09B, tramite il record esterno a `0x433f`. Build Windows Release x64 e rilevamento riusciti. Log in `%TEMP%/blackdahlia-tests-d2d878a5a64f4a3dbed5c958d5dfac4e`.
- Riprendere dal disegno con `SMALL.FNT`. Il percorso Smacker a `0x4124e0` passa lo stile 1 a `0x413819`. La funzione `0x40822a` configura larghezza 400 e altezza −3 per il tipo di finestra sottotitoli `0x17`. Il gestore fa scorrere le righe nel tempo rimanente e riporta il ritardo al primo fotogramma alla fine del filmato.

## Presentazione dei sottotitoli dei filmati

- Con l'opzione Sottotitoli di ScummVM attiva, i filmati AGES mostrano i testi originali con `SMALL.FNT`. La disposizione usa tre righe larghe 400 pixel nella fascia sotto la finestra di dialogo. Le righe scorrono nel tempo rimanente e il comando SUBTITLE imposta il fotogramma iniziale con il fattore 15 del PE italiano. La routine di riproduzione ripristina il ritardo predefinito dopo ogni filmato.
- Build Windows Release x64 `scummvm-l20-e3dcd4f801444230af628451236bfd3c.exe`, rilevamento e modi 7, 127, 12 e 17 riusciti in `%TEMP%/blackdahlia-tests-c7c3a0f3b33e4532b6193a2f3168f5c5`. La prova Windows del modo 127 ha verificato il testo visibile e lo scorrimento durante i 616 fotogrammi di HS109IA. Il collaudo del fascicolo ha verificato che il puntatore disegnato segua il mouse sul rapporto, sulla cartolina e nei due dettagli. Log in `%TEMP%/blackdahlia-live-cursor-k4t1cna1` e `%TEMP%/blackdahlia-live-cursor-7t4p3rcu`.
- Anche la build del solo intervento sui sottotitoli `scummvm-l20-224ba6ed9b094d869eb4d686226fd786.exe` ha superato il rilevamento e i modi 7 e 127. Log in `%TEMP%/blackdahlia-tests-1fd95baf42714b86aee2b50ac6f36200`.
- Restano la visualizzazione del testo delle voci WAV, la verifica visiva dei filmati IAVF con sottotitoli e il confronto con l'eseguibile originale.

## Prosecuzione da C09B a Louie

- La prova riusa la registrazione delle aree interattive del panorama e conserva gli stati impostati da INIT. Helen può ricevere il sacco di rune anche durante l'attesa dei nuovi argomenti. La risposta di C09B a `0x3185` imposta 123 a `0x31cc`. È il prerequisito che, insieme a EE108IA, apre il percorso di ritorno a Louie.
- Il modo 125 è partito da `blackdahlia.076` prodotto durante l'apertura reale, ha eseguito i trasferimenti di WMAP2, ha acquisito 123 nel colloquio di Helen ed è passato dal telefono del deposito, dal santino e dalla valigia di Ernie fino al panorama C07N2. Build Windows Release x64 `scummvm-l20-f6dd007f069e4527b80133bb2df93970.exe`, rilevamento, modo 7 e modo 125 riusciti. Log e salvataggio di fine biblioteca, `blackdahlia.075`, in `%TEMP%/blackdahlia-tests-d2d878a5a64f4a3dbed5c958d5dfac4e`.
- Anche i modi autonomi 7, 23, 24 e 25 hanno superato le verifiche di telefono, santino, fotografia e ritorno a Louie. Log in `%TEMP%/blackdahlia-tests-4b1cc53ef0314a34a5e7e7c307ab243a`. Riprendere dall'identificazione della fotografia con Merylo, dalla consegna a Louie e dal percorso da C10B/N1 a CD2A.
- La build Windows Release x64 del checkpoint `scummvm-l20-3a552f5ad1ba4225856cbea71e6d0ec3.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-7f082cdd7b6d467a9b659eb2050a9164`. La build precedente con i sottotitoli ha superato anche i modi 8, 10, 20 e 9 in `%TEMP%/blackdahlia-tests-8c8b7ab6052347d3a631acf297ce3317`.

## Primo bersaglio e sconfitta in C10B

- L'area di ingresso in N2 ricentra il panorama corrente con il comando CENTERING prima di riprodurre C10W12. La vista N2 assegna precedenza al rettangolo del bersaglio sull'area che gestisce i colpi mancati. Il ramo di sconfitta completa il filmato originale e applica il comando di fine partita senza destinazione successiva.
- Il modo 129 è passato dal panorama iniziale di C10B a C12A con i due colpi e i filmati originali. Il modo 29 ha riprodotto il ramo temporizzato di sconfitta e il ramo vincente fino a C12A. Log in `%TEMP%/blackdahlia-tests-8cadc164b07d4303b1c15648db703277` e `%TEMP%/blackdahlia-tests-6001fde5d2af4fc398f1291b564507be`. Restano il percorso parallelo da N3, l'esaurimento dei proiettili e il confronto con l'eseguibile originale.
- La build Windows Release x64 del checkpoint `scummvm-l20-5d4c0091cf8647109069a8491a783846.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-e2166d94e3ad4b6bb56542249322379c`.

## Prosecuzione da Louie a CD2A

- Il modo 126 ha ripreso il salvataggio acquisito in biblioteca, è arrivato di nuovo a Louie e ha scritto `blackdahlia.074` in `%TEMP%/blackdahlia-tests-3a44c921325f4e5a934dfba052be3621`. Build Windows Release x64 `scummvm-l20-2d37a7f30fed456a99ea26f04ba09ff4.exe`.
- Il modo 128 ha usato quel file. Il primo tentativo con la foto segue il rifiuto originale, poi WMAP2 porta a C03B. Il dialogo a `0x0cd6` riproduce PM103ID. Dopo il ritorno a Louie, `use_inventory` a `0x1c97` segue il ramo da `0x1cbe`, riproduce LF107IB e apre C10B. Il collaudo esegue entrambi i colpi e raggiunge C12A/N0 attraverso CD2A. Scrive `blackdahlia.073` in `%TEMP%/blackdahlia-tests-472a18da5dee4b86be13d9487aeab623`. Build Windows Release x64 `scummvm-l20-db111aa9ecff4d2499d2107b2e625628.exe`. Rilevamento e modi 7, 29, 129 e 128 riusciti.
- Riprendere dal salvataggio di CD2A per verificare il colloquio di C12A, le indagini di C13A, C16A e la visita a C15A. Il test indipendente del modo 32 con Sottotitoli attivi ha anche verificato l'avvio della fascia di testo durante BS213IA, un IAVF originale. Log in `%TEMP%/blackdahlia-iavf-subtitles-42be9d4ba61a46edbde2ce06b20200d5`.
- La build Windows Release x64 del checkpoint `scummvm-l20-0e1a6475c77b4208a4eed4efa577b5e9.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. I modi autonomi 26 e 27 hanno ripetuto i rami della fotografia. Log in `%TEMP%/blackdahlia-tests-5b86306d07994783a7c37cfa424b8ea6` e `%TEMP%/blackdahlia-tests-c7f4c0e6bfa847759d26224a965c0868`.

## Colloquio a scuola e indagini in C16A

- Il modo 130 ha ripreso C12A/N0 dal salvataggio di CD2A, ha eseguito il dialogo annidato, ha raggiunto C13A con la mappa originale e ha visitato C16A. In C16A/N2 il gestore della cassetta a `0x0c2e` chiama il dettaglio a `0x1094` e assegna 118. Dopo le ceneri e la cassetta, la scelta a `0x1cc1` in C13A ha riprodotto BS213IB1 e abilitato la destinazione C15A.
- Build Windows Release x64 `scummvm-l20-62b6f5aeae4e4c9aa73e2e8c4a0c55ed.exe`. Rilevamento, modo 7 e percorso del modo 130 riusciti. Log e salvataggio `blackdahlia.072` in `%TEMP%/blackdahlia-tests-63b5bdfd99034cd593cf41c013ec05ad`. I salvataggi diagnostici acquisiti lungo il percorso sono conservati localmente anche in `D:/ScummVM-BlackDahlia-Build/checkpoints`. Riprendere da `blackdahlia.072` per il colloquio di C15A e la telefonata di C17A.
- La build Windows Release x64 del checkpoint `scummvm-l20-449408090e3a4fd2958d7a12532e5b71.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-e95b852cabeb4549b5eef026b652881f`.

## Colpi mancati e percorso alternativo di C10B

- Il modo 134 invia i clic al gestore dei colpi mancati di N2 a `0x0c09`, verifica il consumo del sesto proiettile e il ramo `loose` prima della scadenza. La prova riproduce JP110D3 fino al termine. Build `scummvm-l20-96ca8cb8a41a48f9a34a31530bacbba2.exe`. Log in `%TEMP%/blackdahlia-tests-edf85ca96b54484e8f760fb26441533d`.
- Il modo 135 esegue il passaggio da N1 a N3 dal gestore `0x0b37`, usa l'area originale a `0x0ebf` per raggiungere N3B senza consumare un proiettile e colpisce nella maschera al fotogramma valido. Arriva a C12A/N0 con i filmati originali. Build `scummvm-l20-bec9d3383d0e47ce8bbeced412756564.exe`. Log in `%TEMP%/blackdahlia-tests-f5ecdb7aff7e48dc8ae487afd6101a34`.
- La build Windows Release x64 del checkpoint `scummvm-l20-72d9e7b382e24f9fbd36f9a77c7c8165.exe` ha superato rilevamento, modo 7 e modo 134. Log in `%TEMP%/blackdahlia-tests-b27530f2f8f54c6a8ef2a51f71770d81`.

## Prosecuzione dalle indagini di C13A al vaso di C19A

- Il modo 131 ha ripreso `blackdahlia.072` e ha raggiunto C15A con la mappa originale. Dopo la risposta DW215IA, l'indizio 121 già acquisito in C10B ha abilitato la telefonata di C17A. Sono seguiti i filmati originali fino a C18A, il recupero della statuetta dal carretto e il passaggio a C19A. Le tre visite al vaso hanno assegnato l'oggetto 111. Riprendere da `blackdahlia.071` per l'armadio, il dente e la transizione a CD2B.
- Build Windows Release x64 `scummvm-l20-d910cb7285084c3c87912fb60701e251.exe`. Rilevamento, modo 7 e percorso del modo 131 riusciti. Log e salvataggio acquisito in `%TEMP%/blackdahlia-tests-dfdc11e55ce7443cac63670b606415e2`. Una copia verificata di `blackdahlia.071` è in `D:/ScummVM-BlackDahlia-Build/checkpoints`.
- La build Windows Release x64 del checkpoint `scummvm-l20-0ae9046a19df44da94ce892689a1886e.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-426b732e73a249beab30fab2b7fe977c`.

## Conferma originale del ripristino

- Nel PE italiano `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`, `0x40ecf2` manda il clic su una scheda al ramo Ripristina a `0x40f067`. La chiamata a `0x40f113` disegna la quarta bitmap dell'elenco `save*.bbm`, `SAVE3.BBM`, alle coordinate (264,134). La didascalia parte dal riquadro a (274,144) e il menu da (274,209). Il testo proviene da `GAMETEXT.TF` alle voci 74, 60 e 61. La composizione usa la bitmap, i testi e `CASUAL.FNT` dai dati installati.
- Il test Windows con il mouse ha verificato il cambio dell'immagine, il ritorno alla stessa pagina dopo No e il ripristino dopo Sì dal menu principale e dalla barra. Include impostazioni, Guida, nomi, sovrascrittura e cambio pagina. Log in `%TEMP%/blackdahlia-live-cursor-ac9jm7zq`. La build `scummvm-l20-7885d27b415c4956a97bc97e3790470c.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-8139d272f7a74417a0777eeae34f5674`. Resta il confronto visivo con l'eseguibile originale.
- La build Windows Release x64 del checkpoint `scummvm-l20-5807fd44e73648238cc79f702385a898.exe` ha superato di nuovo il rilevamento, i modi 7 e 20, l'avvio da salvataggio e la prova con il mouse. Log in `%TEMP%/blackdahlia-tests-047113ff8ca04cdaa6c94d8416bd691f` e `%TEMP%/blackdahlia-live-cursor-ys9b6q7r`.

## Prosecuzione da C19A a CD2B

- Il modo 132 riprende `blackdahlia.071` da N3. Il cammino di ritorno usa il gestore originale `0x119d`. La cassetta apre l'armadio di C19A con l'anello e assegna l'invito 109. Il ritorno a C16A percorre la camminata da N1 a N2 da `0x0b90` e usa la chiave 119 sul cassettone P15 per raccogliere il dente 112. Segue il colloquio a C13A alle scelte `0x1d29` e `0x1d51`, che assegnano il flag 38. A C15A, le scelte `0x1651`, `0x1687`, `0x16af` e il nuovo ingresso portano a C15B/N2 con l'invito e il dente ancora nell'inventario.
- Il modo 132 è riuscito nella build Windows Release x64 `scummvm-l20-6d5b16d5deeb442482ce3f23e1bafd7e.exe`. I log e `blackdahlia.070` sono in `%TEMP%/blackdahlia-tests-4781a8279e92480b890187b5cc8344c2`. Una copia verificata del salvataggio è in `D:/ScummVM-BlackDahlia-Build/checkpoints`. Riprendere da C15B per la cassaforte, la scuola e la visita a C21B.
- La build Windows Release x64 del checkpoint `scummvm-l20-4173625510e840ddadcbe88578fb8b1b.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-cde3880bcce24f458c65c339ae32581d`.

## Elenco dell'inventario e numeri di pagina originali

- Nel PE italiano, `0x4087f0` riusa il carattere SMALL.FNT inizializzato da `0x4031e0`. L'elenco a `0x409220` parte da (502,20). Oltre 25 oggetti, il gestore riduce la vista a 24 righe e dispone `INV2.BBM`, `INV3.BBM` e `INV4.BBM` a (500,366), (538,377) e (572,377). L'inventario legge quelle bitmap dalla cartella originale e fa scorrere gli oggetti in entrambe le direzioni.
- `INVENTOR.AEX` definisce in INV4 l'area a `0x157e` e il comando del puzzle a `0x1597`. Il clic sull'anteprima del sacco apre P2, poi torna all'inventario. Il pulsante Usa invia direttamente il segnale di scena quando il bersaglio è disponibile. I selettori diagnostici di filmati, dettagli, collegamenti e riquadri rimangono accessibili con le modalità di prova.
- Il gestore del raccoglitore a `0x40e3f3` legge il testo 67 da `GAMETEXT.TF`. La chiamata a `0x40e484` ruota l'etichetta e il blit a `0x40e4ad` la centra nella fascia di 23 × 69 pixel a (84,95). La build usa il testo originale e il carattere CASUAL.FNT.
- Build Windows Release x64 `scummvm-l20-73c1a83b8306497da310ec819784557e.exe`. Rilevamento, modi 7, 20 e 75 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-743f5affe2694fd2923e2e4bb389de18`. Le prove con il mouse hanno verificato l'ingresso e il ritorno da P2, le frecce, Usa, l'etichetta della pagina, la conferma di ripristino e l'accesso all'inventario dopo i tasti diagnostici. Log in `%TEMP%/blackdahlia-live-cursor-hjv01fku` e `%TEMP%/blackdahlia-live-cursor-87hhy206`.

## Prosecuzione da C15B a C24B

- Il modo 133 ha ripreso `blackdahlia.070` da C15B/N2. La camminata W24 porta a `0x100d` e al panorama C15S4. La prova ha aperto P11, letto il fascicolo, preso il lasciapassare e raggiunto C12B. A C21B ha eseguito le due risposte, poi ha consegnato a C26B l'invito 109 già raccolto a C19A. L'esito JM226IC1 lo sostituisce con 116. Il ritorno a C21B e WP221IC1 hanno abilitato la destinazione C24B. La prova ha riprodotto CIN224A fino all'ingresso in N1.
- Il modo 133 è riuscito nella build Windows Release x64 `scummvm-l20-6d5b16d5deeb442482ce3f23e1bafd7e.exe`. Log e `blackdahlia.069` in `%TEMP%/blackdahlia-tests-4781a8279e92480b890187b5cc8344c2`. Una copia verificata del salvataggio è in `D:/ScummVM-BlackDahlia-Build/checkpoints`. I modi autonomi 40, 42 e 43 sono riusciti in `%TEMP%/blackdahlia-tests-a0f7dce704dc427cbceea798a59c2fdd`. Riprendere da C24B per il sigillo, il colloquio e la piuma.
- La build Windows Release x64 del checkpoint `scummvm-l20-066961bb5a094b9ab9228ac7a25f964a.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-ab5f78759ffc402185297dbd3528e17f`.

## Prosecuzione da C24B a CD2C

- Il modo 136 ha ripreso `blackdahlia.069` da C24B. La soluzione di P22 assegna il sigillo e porta a C22B. WMAP apre C21B, dove la scelta originale `0x2085` riproduce WP221ID dopo WP221IB. La visita seguente a C12B raccoglie la piuma 113 dal dettaglio a `0x08e5`. Il rientro a C22B con il dente 112 raccolto in C16A completa CIN222A e DW222IA e raggiunge C22C/N1 attraverso CD2C.
- Il modo 136 è riuscito nella build Windows Release x64 `scummvm-l20-6d5b16d5deeb442482ce3f23e1bafd7e.exe`. Log e `blackdahlia.068` in `%TEMP%/blackdahlia-tests-4781a8279e92480b890187b5cc8344c2`. Una copia verificata del salvataggio è in `D:/ScummVM-BlackDahlia-Build/checkpoints`. I modi autonomi 44 e 45 sono riusciti in `%TEMP%/blackdahlia-tests-abf648ecd15a4ffe8e4522b5898b7e3b`. Riprendere da C22C per l'apparecchio, la torcia e il museo.
- La build Windows Release x64 del checkpoint `scummvm-l20-9dc7b624ce7946aa9375043c81bbfc96.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-972a8a3d799b40c2aa9b48ab99ae5862`.

## Avvisi originali dell'inventario

- Nel PE italiano, `0x40874a` legge il testo 78 e `0x408772` apre la finestra DBMENU larga 300 pixel per l'inventario vuoto. Il controllo Usa a `0x408ea4` lascia l'elenco aperto quando il segnale manca. Il ramo a `0x4090ca` riproduce NOINV.WAV, caricato a `0x408941`. L'avviso ora riusa la finestra, il carattere e il testo originali. Nel panorama, una scelta incompatibile riproduce quel suono e rimane nell'inventario. Nei dettagli, un uso rifiutato dopo la selezione riprende la vista con lo stesso suono.
- Il riquadro di 500 × 452 pixel è impostato dall'originale a `0x40869a`. Le immagini di quella misura sono mostrate a dimensione nativa. Il confronto delle immagini più alte e della loro navigazione resta aperto.
- Build Windows Release x64 `scummvm-l20-6fa0523a844b4ee48a6b50dbe2ea359c.exe`. Rilevamento, modi 7, 20, 34 e 39 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-29ace942a65940e28977c8b7f909f80c`. La prova con il mouse ha verificato il rifiuto, il ritorno da P2, le frecce, l'uso consentito e la chiusura dell'avviso. Log in `%TEMP%/blackdahlia-live-cursor-w2el5sfw`. Menu e Guida ricollaudati in `%TEMP%/blackdahlia-live-cursor-of4_zskw`. Il modo 74 ha ripetuto i rami di E13, l'esito di P2 e il passaggio a E14 su una build con le modifiche precedenti all'avviso. Log in `%TEMP%/blackdahlia-tests-0c2d2e25cc2e4d3ebd22c9fa3a966dbf`.

## Prosecuzione da C22C al primo panorama di CD3A

- Il modo 137 ha ripreso C22C/N1 da `blackdahlia.068`, completato le due camminate e raccolto il disco 124 dopo l'evento differito. L'uso nell'apparecchio ha aggiornato 304 e 184 e il gesto successivo ha riprodotto il filmato originale, caricato l'illuminazione ed è entrato nel museo C23C. La camminata a `0x0e0c` e la soluzione di P21 dal gestore `0x0f90` hanno assegnato 115, 136 e 5. Il collaudo ha attraversato la cartolina di CD3A e riprodotto MC330A prima del primo panorama di C30A.
- Il modo 137 è riuscito nella build Windows Release x64 `scummvm-l20-6d5b16d5deeb442482ce3f23e1bafd7e.exe`. Log e `blackdahlia.067` in `%TEMP%/blackdahlia-tests-4781a8279e92480b890187b5cc8344c2`. Una copia verificata del salvataggio è in `D:/ScummVM-BlackDahlia-Build/checkpoints`. I modi autonomi 48 e 49 sono riusciti in `%TEMP%/blackdahlia-tests-65c19af1559945cda1a115967a9e6255`. Riprendere da C30A, con il colloquio di Cassandra e il primo sogno.
- Le regressioni dell'interfaccia dalla build `c26a947` hanno verificato i modi 8, 10, 12 e 46 e il movimento del puntatore visibile nel fascicolo. Log in `%TEMP%/blackdahlia-tests-a1c2befc45fe4a1e97006d201079d190` e `%TEMP%/blackdahlia-live-cursor-6hqklewo`.
- La build Windows Release x64 del checkpoint `scummvm-l20-746690f3c71a4fd5a4bd5f9c02832d52.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-167bdad63ff64da18a800bc1fb576de2`.

## Imposte originali P29

- Il comando AGES 29 di C33A ora sospende lo script mentre è aperta l'imposta e riprende dopo il rilascio. Il motore legge le nove immagini, maschere, clip e il suono da P29/PUZZLE.PL con le coordinate del PE. La nona imposta completamente aperta assegna il flag 229. Un rilascio parziale fa tornare l'imposta alla posizione iniziale.
- La build Windows Release x64 `scummvm-l20-4dd5a7ec34b64e3dab4e61069addd4e8.exe` ha superato rilevamento, modo 7 e modo 142 in `%TEMP%/blackdahlia-tests-f5b063106e3e49f5bfafa6469367832a`. La prova Windows con il mouse ha confrontato il fotogramma iniziale con l'apertura parziale, ha verificato la chiusura automatica e il rilascio risolutivo. Log in `%TEMP%/blackdahlia-live-cursor-u0dezq5t`. Resta da attraversare C33A durante la partita, incluse le luci e la busta.
- Le modalità di collaudo più recenti sono state raggruppate in una funzione per rispettare il limite di annidamento di MSVC. L'avvio ordinario mantiene il proprio percorso.
- La build Windows Release x64 del checkpoint `scummvm-l20-06d8e1abe69646cd8d40086929def10f.exe` ha superato il rilevamento, i modi 7, 20 e 142, l'avvio da salvataggio e la prova con il mouse. Log in `%TEMP%/blackdahlia-tests-3289c42bbe904ac38ddc0c350b8d73b7` e `%TEMP%/blackdahlia-live-cursor-0s5vg0kt`.

## Primo sogno da C30A a D04A

- Il modo 138 riparte da `blackdahlia.067` e sceglie in ordine `0x25a8`, `0x25c6` e la conferma del sottomenu a `0x27ec`. Dopo MC330IA, MC330IB e W330B, la trance attraversa CIN3D2A e raggiunge D02S1. P27 assegna 228 e apre D03A. Gli otto percorsi dei pianeti conducono al panorama D04A/N2.
- Log e salvataggio `blackdahlia.066` in `%TEMP%/blackdahlia-tests-d443fa9c755a4668b6066e1bf4a57d2e`. Una copia verificata è in `D:/ScummVM-BlackDahlia-Build/checkpoints`. Riprendere da D04A e vedere anche il quarto sasso, che abilita il battiscopa di C33A. Il percorso della visione va poi collegato al colloquio con Sullivan e al fascicolo.
- La build Release x64 del checkpoint `scummvm-l20-7df0410c252441089b5407ac0dd273bd.exe` ha superato rilevamento, modi 7, 20, 57 e 60 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-9461a246ef8a4c80956e15a0a41e2b45`.

## Dalla vasca al museo della torre

- Il modo 140 riparte da `blackdahlia.066`, riproduce le due visioni originali della vasca, compreso AS3D4A dal quarto sasso a `0x0a59`. Esc chiude il sogno. Il colloquio con Cassandra a `0x2762` riproduce MC330IF. La mappa conduce a Sullivan, i due argomenti abilitano C31A e il collaudo scrive `blackdahlia.065`.
- Il modo 141 riparte da `blackdahlia.065`, verifica le 19 schede del fascicolo di Merylo, il secondo colloquio su Hess, il medaglione, P35 e le tre camminate con gli undici dettagli del museo della torre. Scrive `blackdahlia.064` in C41A.
- Entrambi i modi sono riusciti in Release x64 `scummvm-l20-bd0a8bc3aeea48b4a17a8e04fb99e324.exe`. Log in `%TEMP%/blackdahlia-tests-6dfe32c4094f4902a37a27819ce7d3b9`. I due salvataggi sono in `D:/ScummVM-BlackDahlia-Build/checkpoints` con hash verificati. Riprendere da C41A e tornare al fascicolo per gli indizi di Santini e del cimitero.
- La build Release x64 del checkpoint `scummvm-l20-cddee89df6df4bc89c3be457ccc34e1d.exe` ha superato rilevamento, modi 7 e 20 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-4c6b4aab1edd461cb6b610da7ac17269`.

## Valvole originali P32 del passaggio sotterraneo

- C35B/N27 chiama P32 a `0x40a1` con il risultato 230. Il motore carica lo sfondo PCX, le quattro posizioni di ogni valvola, le animazioni dei quattro manometri, il manometro di riferimento e i tre suoni dal contenitore originale. Le posizioni provengono dal PE italiano e le pressioni e la risposta da P32.INI.
- Il modo 146 ha superato i limiti delle rotazioni, le soglie del trascinamento e l'allineamento dei quattro manometri. Il modo 147 con `--pipe-valves` ha verificato il puntatore in due punti, il fine corsa, il cambiamento dei fotogrammi e la soluzione con eventi Windows di pressione, trascinamento e rilascio. Log in `%TEMP%/blackdahlia-tests-916483e590be483b9e465937c9b6d3cc` e `%TEMP%/blackdahlia-live-cursor-k02fkxzi`. Resta da raggiungere P32 lungo le camminate di C35B e verificare l'uscita a C37B.
- La build Release x64 del checkpoint `scummvm-l20-69a8ec5271f3494e94634e9fb3093345.exe` ha superato rilevamento, modi 7, 20 e 146, avvio da salvataggio e ripetizione del modo 147 con il mouse. Log in `%TEMP%/blackdahlia-tests-79d9f97790c0430fa680dfa017cb81c8` e `%TEMP%/blackdahlia-live-cursor-kgirnayc`.

## Luci, battiscopa e busta di C33A

- C33A/N2 e N3 alternano le due immagini panoramiche originali con gli interruttori a `0x1718` e `0x20a7`. Il passaggio conserva l'inquadratura verticale e orizzontale. La nona imposta assegna l'indizio 129 dopo JP333A.
- La visione AS3D4A abilita il battiscopa a `0x15c8`. Il dettaglio apre il vano, raccoglie la lettera 130, prende la busta 132, riproduce i tre segmenti originali di JP333B2 e apre la mappa AGES. Il modo 144 predispone solo AS3D4A e verifica il ramo completo, compreso il ritorno all'inquadratura originale. Log in `%TEMP%/blackdahlia-tests-60411f7228cf44fbb58c402ed6d1a62c`. Resta da completare il percorso continuo dal fascicolo al cimitero senza predisporre indizi.
- La build Release x64 del checkpoint `scummvm-l20-095f196695124b59b873fc1159f9af59.exe` ha superato rilevamento, modi 7, 20, 144, 34 e 39 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-d3ddb2db60064638bfebe0a6bda39494`.

## Sotterranei del cimitero e sbarre dell'anticamera

- Il modo 148 ha superato le dieci camminate originali da C35B/N1 a N27, la bussola, P32 e il passaggio a C37B. Tra le clip AGES applica la dissolvenza, la cancellazione rettangolare e l'arresto dei suoni nel loro ordine originale. Il salvataggio prima di N27 ripristina la bussola e conserva i parametri della camera.
- C38B chiama P34 a `0x0694`. Il motore usa le otto animazioni delle leve, le sei delle sbarre, lo sfondo e i suoni da P34/PUZZLE.PL. P34.INI associa a ogni leva gli stati delle sbarre. Il modo 149 verifica la soluzione da AGES. Il modo 150 ha verificato il puntatore in due punti, la variazione dei fotogrammi della sbarra e l'apertura completa con il mouse.
- Prima prova delle camminate in `%TEMP%/blackdahlia-tests-60411f7228cf44fbb58c402ed6d1a62c`. Log di P34 in `%TEMP%/blackdahlia-tests-97ac2c37c3e5406c91996f02287f91c7` e `%TEMP%/blackdahlia-live-cursor-nne9etd6`. Restano le diramazioni del labirinto e il collaudo continuo da C37B attraverso Winslow fino a C39B.
- La build Release x64 del checkpoint `scummvm-l20-77abaed60da543a99a72e067f48f5bd5.exe` ha superato rilevamento, modi 7, 8, 9, 10, 20, 146, 148, 149, avvio da salvataggio e modo 150 con il mouse. Log in `%TEMP%/blackdahlia-tests-d7d9143216dc4d8d94522b2a665aa3b0`, `%TEMP%/blackdahlia-tests-64cf912a2e0640ac9aed69dc6b66e538` e `%TEMP%/blackdahlia-live-cursor-2c8us_9o`.

## Percorso continuo dal fascicolo al cimitero

- Il modo 140 ha riprodotto anche DE3D4A al settimo sasso di D04A, gestore `0x0b85`. Il modo 141 ha conservato AS3D4A e DE3D4A nel salvataggio alla torre. I file aggiornati `blackdahlia.065` e `blackdahlia.064` e i log sono in `%TEMP%/blackdahlia-tests-7fd3fb7cbeec438c8dbeb7e09a5626f0`.
- Il modo 145 torna a C31A dal museo. Nel fascicolo parla con Merylo, gira due volte il foglio e seleziona l'indizio di Santini. La seconda scheda sblocca il cimitero. C33A riproduce CIN333B, il colloquio MS333IA e l'arrivo davanti alle imposte. Il collaudo ha risolto P29, ha ottenuto 129, 130 e 132, ha visto JP333B2 e ha seguito la mappa attraverso C34A, CD3B e CIN334A. Il nuovo salvataggio `blackdahlia.063` è nel primo panorama di C35B e ripristina la bussola.
- Log del modo 145 in `%TEMP%/blackdahlia-tests-74ebbc37ec704972bdd922e3e3e03756`, build Release x64 `scummvm-l20-b980016338e34c6688cd1bd032c91054.exe`. Le copie verificate di `.063`, `.064` e `.065` sono in `D:/ScummVM-BlackDahlia-Build/checkpoints`. Riprendere da `.063`, con il labirinto, le valvole e il colloquio di Winslow.
- La build Release x64 del checkpoint `scummvm-l20-58d225bafec54d85afabdb96a7947f97.exe` ha superato rilevamento, modi 7, 20, 34 e 39 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-338d224a1063461994284126c53d2a8f`.

## Interruttore e leve del labirinto C35B

- L'interruttore di N9 a `0x2980` alterna gli inserti PCX originali e avvia o interrompe C35FAN. L'inserto usa le coordinate del panorama animato. Il modo 155 verifica entrambi i rami e il flag 301.
- N13 risolve i segnali originali di ciascuna leva e riproduce le due animazioni Smacker corrispondenti alle posizioni indicate da AGES. Una leva scambia la disponibilità dei due hotspot e quella centrale aggiorna 301. I campioni originali vengono riprodotti al volume indicato dal comando e i campioni posizionali seguono la colonna nella scena. Il modo 156 ha verificato entrambe le direzioni di tutte e tre le leve.
- Prime prove riuscite in `%TEMP%/blackdahlia-tests-37d98295909740e7981fee15afd0644a`. Resta da confrontare la resa delle diramazioni con l'eseguibile originale e verificare come l'originale ripristina le posizioni entrando nelle stanze da un salvataggio.
- La build Release x64 del checkpoint `scummvm-l20-b1a708861e1d47d6a286fa3e4d468ac9.exe` ha superato rilevamento, modi 7, 20, 47, 155 e 156 e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-e34ed6c6bee4406eb30d67cd6edb3262`.

## Winslow, croce del cimitero e anticamera

- Il modo 152 ha ripreso C35B dal salvataggio `blackdahlia.063`. Dopo le dieci camminate conserva la bussola in `blackdahlia.062`, risolve P32 e ascolta VO337B alla croce di C37B. Raggiunge Winslow in C32B e seleziona i tre argomenti originali. DW332IB2 riapre C37B da N2 e il passaggio alla croce esegue CIN337B, aggiorna NOTEBOOK e raggiunge C38B. La soluzione di P34 dà 231 e l'arrivo originale a C39B scrive `blackdahlia.061`.
- Log del modo 152 in `%TEMP%/blackdahlia-tests-37d98295909740e7981fee15afd0644a`, build Release x64 `scummvm-l20-e832de20418e44b2a0fb424761c41a1c.exe`. Le copie verificate di `.061` e `.062` sono in `D:/ScummVM-BlackDahlia-Build/checkpoints`.
- Il modo 153 ha verificato il filmato originale CIN339B2, la disattivazione della grata e il viaggio C39B → C40 → C41B. Log in `%TEMP%/blackdahlia-tests-cc8024e72b814ed1b988317bdb7b4595`. Riprendere da `.061`, aprire la grata, recuperare l'oggetto dei candelabri e tornare da Cassandra.

## Candelabri, secondo sogno e ingresso nel quarto disco

- Il modo 154 riparte da blackdahlia.061. Riproduce CIN339B2, attraversa il museo, risolve P36 e ottiene l'oggetto 131. Torna da Cassandra attraverso la mappa, sceglie l'argomento originale e segue la vasca di D04B fino a C41B/N4.
- Il colloquio, la camminata, l'evento ACTIVE ritardato e la porta segreta conducono a CIN342A, CD4, CIN401 e CIN401A. Il modo scrive blackdahlia.060 nel primo panorama di E02. Log in %TEMP%/blackdahlia-tests-37d98295909740e7981fee15afd0644a con la build Release x64 scummvm-l20-e832de20418e44b2a0fb424761c41a1c.exe. Una copia verificata di .060 è in D:/ScummVM-BlackDahlia-Build/checkpoints.
- Riprendere da .060 per attraversare la cassaforte, le tre porte e l'argano. Verificare anche la localizzazione delle risposte digitate durante il ritorno alle prove del telefono e del treno.
- La build Release x64 del checkpoint scummvm-l20-333c364f99004bdda826a6c234d52aa6.exe ha superato rilevamento, modi 7, 20, 47 e avvio da salvataggio. Log in %TEMP%/blackdahlia-tests-5b05a39e04e543f7b3cdefb2844750a0.

## Risposta digitata negli schermi originali

- Il campo di risposta del telefono e del conduttore usa SMALL.FNT, DBMENU0.BBM, il testo dello script e lo stile previsto dall'opcode 0x19. Rimane sovrapposto alla scena in corso. Invio consegna la risposta, Esc la annulla e si ripristinano l'immagine e la palette della scena.
- La build Release x64 scummvm-l20-3715c436c4cc49018ff1c21b2d4f1311.exe ha superato i modi 18, 23 e 81. Le prove Win32 dei modi 166 e 167 hanno verificato il testo digitato a schermo, la correzione con Backspace, Esc sul telefono, la conferma e i filmati ottenuti con le risposte corrette. Log in %TEMP%/blackdahlia-live-cursor-vk_5ppzz e %TEMP%/blackdahlia-live-cursor-8ztcrnx4.
- Il controllo del fascicolo di Finster nei due dettagli e al ritorno ha superato la prova col puntatore a schermo. La prova del dialogo di Merylo ha verificato la selezione del quarto argomento e le frecce in entrambe le direzioni. Log della build 592266a in %TEMP%/blackdahlia-live-cursor-ib4qv25w e %TEMP%/blackdahlia-live-cursor-1cbgl4rq.
- Anche il modo 36 ha superato la regressione del telefono. La build Release x64 del checkpoint scummvm-l20-72289f113d45429a953af0f32cc75a7e.exe ha superato rilevamento, modi 7, 20, 23, 81 e avvio da salvataggio. Log in %TEMP%/blackdahlia-tests-b56b02119f8e453b8e7971d33fced11f e %TEMP%/blackdahlia-tests-bfbe50ac32544583b4a6f123f4351374.

## Cassaforte, argano e tempio nella partita continua

- Il modo 157 riparte da blackdahlia.060. Verifica P38, le tre porte P39–P41 e l'uscita a E05. Segue l'indizio della torcia, aziona P42 e apre il passaggio a E07. Scrive blackdahlia.059 con torcia, bussola e oggetti acquisiti nella partita. Log in %TEMP%/blackdahlia-tests-37d98295909740e7981fee15afd0644a.
- Il modo 158 usa .059. Attraversa la cripta fino a N19, ripristina la bussola, apre la terza porta e risolve i quattro cilindri. Usa il sacco già ottenuto da Helen per P2 e ripristina le posizioni delle rune. Apre gli inserti di E13, prende il pugnale e arriva in E14 dopo CIN414A. Scrive blackdahlia.058. Log in %TEMP%/blackdahlia-tests-89f9aead40704df1b40ea84a9a99ae33.
- I salvataggi .059 e .058 sono in D:/ScummVM-BlackDahlia-Build/checkpoints con hash di copia verificati. Riprendere da E14 con i colloqui della chiesa, la base aerea e il treno.
- La build Release x64 del checkpoint scummvm-l20-1724aee5fca54d9c861fdd7502b0aec6.exe ha superato rilevamento, modi 7, 20, 65, 75 e avvio da salvataggio. Log in %TEMP%/blackdahlia-tests-613b35c3e5534835864c2b352a3c9c52.

## Inquadratura originale della cabina C06B

- C06B/N6 copia un ritaglio da C06S6.PCX nella finestra panoramica da 600 × 300, centrata a (20, 90). Gli ingressi 0x1147 e 0x117d selezionano riga 244 e centro orizzontale 516. Il ritaglio inizia a (216, 244). La traduzione delle coordinate del puntatore segue il ramo a 0x40d947 e scarta i clic fuori dalla finestra.
- Il modo 166, tramite --text-prompt phone, ha verificato entrambe le fasce, il movimento del puntatore sulla cabina, il clic all'interno, il numero digitato e le due risposte. Log in %TEMP%/blackdahlia-live-cursor-mrh2eexk. La build Release x64 scummvm-l20-16358525389e4b2eaca2ea5d8e89d4bd.exe ha superato rilevamento, modi 7, 8, 9, 10, 20, 23 e avvio da salvataggio. Log in %TEMP%/blackdahlia-tests-4ddb95f6b56d46e5af05fcce2297c803 e %TEMP%/blackdahlia-tests-225da303690a4f53baf725fb417be3c8.
- La build Release x64 del checkpoint scummvm-l20-7798ec3b9f4a42dea338a1f7273f753b.exe ha superato rilevamento, modi 7, 8, 10, 20, 23 e avvio da salvataggio. Log in %TEMP%/blackdahlia-tests-faee11a2090549c5b0b86ec2efbdb2b0.

## Dalla chiesa al registro del conduttore

- I modi 159–161 riprendono da blackdahlia.058. Il modo 159 seleziona entrambi gli argomenti in E14, riproduce CIN414B e CIN416A, verifica Jennings e il baule P52, prende le lettere di Collins e riproduce CIN5T1A. Scrive blackdahlia.057 all'ingresso del vagone ristorante.
- Il modo 160 ispeziona posacenere e pianta, percorre i sei vagoni e scrive blackdahlia.056 in T03. Il modo 161 usa la pianta, risponde al conduttore, raccoglie lo spago e lega la valigia. Verifica il ripristino del timer, arriva all'ufficio vuoto e sfoglia le tre pagine del registro prima di tornare in corridoio. Scrive blackdahlia.055.
- Log in %TEMP%/blackdahlia-tests-89f9aead40704df1b40ea84a9a99ae33, build Release x64 scummvm-l20-3715c436c4cc49018ff1c21b2d4f1311.exe. Le copie di .057, .056 e .055 in D:/ScummVM-BlackDahlia-Build/checkpoints hanno hash verificati. Riprendere da .055 con la cabina di Winslow, il secondo colloquio e la cassa del treno.

- La build Release x64 del checkpoint scummvm-l20-a545a786f87b4d129a89c920c0675d79.exe ha superato rilevamento, modi 7, 20, 81, 84 e avvio da salvataggio. Log in %TEMP%/blackdahlia-tests-5020e8b892aa4b5f90d17a20b883d2fd.

## Geometrie del sacco di rune nell'inventario

- P2 usa BG.PCX, RUNES.DAT, GEM.GS, TOP.GS, i 24 tasselli GS e le texture MCG di RUNES.PL. Il gioco legge questi file direttamente dai dati installati. Il bordo del telo si sovrappone all'inventario originale e i pulsanti restano visibili.
- Per il PE italiano SHA-256 df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43, il lettore PHSG versione −4 è a 0x46b940, il gestore TRAP a 0x46ba24, i gradienti U e V a 0x46aba3 e 0x46ac81 e l'area da 500 × 450 a 0x437f44. tools/inspect-rune-mesh.py verifica i riferimenti di 26 modelli senza estrarre le risorse. Il rasterizzatore ricava le aree interattive dalle stesse facce che disegna.
- Il modo 75 verifica le posizioni iniziali, la possibilità di raggiungere tutti i 24 alloggiamenti ruotando la gemma, la soluzione sfalsata e il caso con due tasselli scambiati. La prova Windows --rune-mesh verifica il puntatore in due punti, la rotazione della gemma, il trascinamento e il ritorno alla lista originale. La proiezione e l'illuminazione sono approssimate. Restano il confronto fra i fotogrammi dei due motori e il collaudo con il mouse dell'intera combinazione.

- La build Release x64 del checkpoint scummvm-l20-b9f41b5dfebd42ab82eb272cc235f181.exe ha superato rilevamento, modi 7, 20, 74, 75 e avvio da salvataggio. Il modo 74 ha preso il pugnale e riprodotto CIN414A fino a E14. Log in %TEMP%/blackdahlia-tests-400e8769b50d4d3abb63e4b90303f945. Prove reali per P2, i dettagli del fascicolo di Finster, la quarta scelta del dialogo di Merylo e i menu di gioco in %TEMP%/blackdahlia-live-cursor-kzcf1_n0, %TEMP%/blackdahlia-live-cursor-n0vl9b5n, %TEMP%/blackdahlia-live-cursor-uttf040s e %TEMP%/blackdahlia-live-cursor-_di4meiw.

## Clic dall'enigma ai comandi dell'inventario

- Un clic sui comandi originali accanto a P2 torna all'inventario ed esegue il comando con lo stesso clic. La perdita del focus rilascia il tassello o la gemma. Il motore registra sul log un errore di transizione durante la partita e mantiene la finestra diagnostica nei modi di sviluppo.
- Build Release x64 scummvm-l20-b6d031fbdd4b41a48aad54ae0bcc1cbf.exe. Rilevamento, modi 7, 8, 10, 20, 75 e avvio da salvataggio in %TEMP%/blackdahlia-tests-18a74938934f4aed8da706cc6c912587. La prova Windows --rune-mesh ha verificato lo scorrimento della lista al primo clic sulla freccia con P2 aperto. Log in %TEMP%/blackdahlia-live-cursor-jheg2dfy.

## Cabina di Winslow, cassa P59 e arrivo a Los Angeles

- Il modo 162 usa blackdahlia.055, risale i vagoni, apre la cabina di Winslow e legge entrambi i documenti. Riproduce CIN5T5A e torna a T04D/N2, dove scrive .054. Log in %TEMP%/blackdahlia-tests-f307660f4a564b259ce4c32eb8e7e569.
- Il modo 163 riprende da .054 e usa gli indizi già ottenuti dal registro e dalla cabina. Torna dal conduttore per Collins, legge il registro dei bagagli, risolve P59 con i 19 clic e torna da Alice. Riproduce i tre argomenti, CIN5T1B1 e i tre segmenti di CIN5T1B2 prima di scrivere .053 in L01. Log in %TEMP%/blackdahlia-tests-4701d2c0c2654ff98d04a352a5314e73.
- Le copie verificabili di .054 e .053 sono in D:/ScummVM-BlackDahlia-Build/checkpoints. Riprendere da .053 con il telefono dell'albergo e la spedizione del pacco dal deposito.

- Build Release x64 del checkpoint scummvm-l20-2cbd5c194f874df59958be314ce7de89.exe. Rilevamento, modi 7, 20, 87 e 92 e avvio da salvataggio riusciti in %TEMP%/blackdahlia-tests-494e9728c2c442a998c9ef4f7cdeb27c.

## Orientamento delle rune e collaudo con il mouse della cassa

- P2 conserva gli angoli quando si chiude e si riapre nell'inventario. Il salvataggio v14 conserva gli angoli insieme alla posizione dei tasselli. Il caricamento v13 usa l'orientamento iniziale di RUNES.DAT. Il trascinamento segue i quattro quarti di grado per pixel e il limite di 184 quarti di grado del gestore italiano a 0x438402.
- Il modo interattivo 173 usa il comando 59, le tre viste di P59 e gli stessi hit test del gioco. La prova Windows ha verificato il puntatore in due viste, l'ispezione degli scomparti e delle bottiglie e la soluzione tramite 19 clic fisici. Ha riprodotto JP5T3E e verificato la disattivazione della cassa.
- Build Release x64 scummvm-l20-aa680c5e5f8c4926b1694f7c563c429f.exe. Rilevamento, modi 7, 20, 74, 75, 92 e avvio da salvataggio in %TEMP%/blackdahlia-tests-a127ec752fb64e0981f790067b6f15b5. Prove Windows P2, P59 e apertura dal menu di un v13 con successivo salvataggio e ripristino v14 in %TEMP%/blackdahlia-live-cursor-ym0lwwpc, %TEMP%/blackdahlia-live-cursor-3k0wu28o e %TEMP%/blackdahlia-live-cursor-5t6dwsdi.

## Proiezione e soluzione con il mouse del sacco di rune

- Il PE italiano imposta le focali X e Y a 512 e 480, il centro dell'area 3D a (250, 224), la distanza a 154200 e la scala degli attori a 400. La gemma ha un arretramento aggiuntivo di 20000. Impostazioni ai punti 0x4367c7 e 0x46e416, stessa variante italiana indicata sopra. Il rasterizzatore interpola le texture in prospettiva e usa la stessa profondità per individuare le facce col puntatore. Il venticinquesimo record attore di RUNES.DAT posiziona il cappuccio. Resta da confrontare l'illuminazione faccia per faccia con il PE.
- Il modo 75 ha verificato che ciascuno dei 24 tasselli e ciascuna sede hanno coordinate raggiungibili. La prova Windows --rune-solution ha completato la combinazione con 24 trascinamenti reali e verificato il ritorno all'inventario originale. Build Release x64 scummvm-l20-ba112b02c12e49c58b1f4305c00d183d.exe, rilevamento, modi 7, 20, 75 e avvio da salvataggio in %TEMP%/blackdahlia-tests-a55fa283435f46158fa0efcf6965ca83. Log della prova col mouse in %TEMP%/blackdahlia-live-cursor-aoasg2g0. Il modo 74 e il test interattivo di rotazione sono stati collaudati con la stessa proiezione nella build scummvm-l20-99c2115c391f4481ab7f03527c210417.exe, in %TEMP%/blackdahlia-tests-2d595b44c86743c88f890421937c23f3 e %TEMP%/blackdahlia-live-cursor-174v6o2d.

## Dall'albergo di Los Angeles al disco 6

- Il modo 164 riprende da blackdahlia.053. Verifica il telefono, il ritiro del pacco dal deposito, la ricevuta dell'espresso e il rifiuto prima che la consegna abbia avuto tempo di arrivare. Dopo i viaggi sulla mappa, il registro in ricezione dà l'indizio per ABC Trasporti. La ricerca nelle quindici cartelle dell'ufficio trova la spedizione e sblocca L04. Scrive blackdahlia.052.
- Il modo 165 riprende da .052. Parla con Underhill, prende lettera e tovagliolo, li mostra a Ike e segue le indagini da L04 e L05 fino al secondo ritorno a Lizzie. Riproduce CIN5L7B e CIN608A, entra in L08/N1 e scrive blackdahlia.051.
- Le due prove sono riuscite con scummvm-l20-e503635e25c34a4881808a84722106b1.exe. Log in %TEMP%/blackdahlia-tests-4701d2c0c2654ff98d04a352a5314e73. Le copie di .052 e .051 in D:/ScummVM-BlackDahlia-Build/checkpoints sono state confrontate tramite hash. Riprendere da .051 con il colloquio annidato di Ike, la scala antincendio e la camera.
- Build Release x64 del checkpoint scummvm-l20-17fe70464fb74fc48a989ef156462786.exe. Rilevamento, modi 7 e 20 e avvio da salvataggio riusciti in %TEMP%/blackdahlia-tests-5ad62aa46e404b34955425f33488dc2a.

## Pagine alte originali nell'inventario

- INVENTOR.AEX definisce le pagine di tipo 4 per gli oggetti 101, 105, 122, 123 e 125. Entrano in un ritaglio da 500 × 452 a scala nativa come indicato dal PE a 0x40869a, con il trascinamento previsto da DRAG. Gli hotspot lavorano nelle coordinate del foglio dopo avere aggiunto la riga di scorrimento. Le coppie di pagine e il ciclo INV1B → INV1C → INV1A seguono i trasferimenti dello script. Per INV1C l'INIT a 0x135c usa la nota 321 e il cambio pagina riproduce PAPER.WAV. Il ramo del trascinamento a 0x40b860 e i limiti a 0x40d71c descrivono il movimento nativo.
- La prova Windows con il modo 174 ha verificato il puntatore in due viste, lo scorrimento di INV1C fino all'ultima riga e il ritorno alla prima, i cambi pagina di tutti e cinque gli oggetti e la presenza di una sola nota dopo due aperture. Build Release x64 scummvm-l20-defb2db15b874307a92e8fe99f90cc73.exe, log in %TEMP%/blackdahlia-live-cursor-imb99rq9. Rilevamento, modi 7, 12, 20, 24, 34, 39, 75 e avvio da salvataggio in %TEMP%/blackdahlia-tests-2d666c44108b45c693f65a24f5cf16c3.

## Rotazione dei panorami e filmato nascosto

- Nei panorami circolari, mantenere premuto il tasto sinistro e spostare il puntatore in orizzontale fa proseguire la rotazione. Il PE italiano imposta vjoy res a 20 nel ramo a 0x4098de e legge la stessa impostazione da BD.INI. ScummVM normalizza la velocità rispetto al tempo trascorso. Il ramo nativo a 0x40bb06 e 0x40bb42 misura intervalli inferiori a 3000 ms, controlla il contatore a 0x40bb61 e avvia JPSPINEE.TSH a 0x40bb9d. ScummVM legge il filmato originale in BDAHLIA/INTERFAC e ripristina la vista, la palette e il puntatore.
- Il modo interattivo 176 ha esercitato una rotazione lenta e poi due rotazioni rapide opposte col mouse. Il filmato completo è stato riprodotto nelle due direzioni. Dopo ogni riproduzione il puntatore è tornato visibile in entrambi i punti verificati. Build Release x64 scummvm-l20-6a62a40330874ccfaba887dd414569c0.exe. Log in %TEMP%/blackdahlia-live-cursor-7i0nc1f1.

## Proiezione dei panorami parziali e finestra L11

- Il profilo AGES 24 usa la larghezza angolare 2560 e la focale 400 per i panorami parziali di Cassandra, L05 e del treno. La camera, i salvataggi e i clic si fermano ai limiti della sorgente. tools/inspect-panorama-projection.py ha verificato il campionamento del PE italiano a tre altezze per quattro formati circolari, quattro ritagli e un caso sintetico con altezza dispari.
- La finestra L11 entra ora nel gestore piatto durante la partita, con il riquadro di 600 × 300 in (20, 90) e la riga iniziale 262. Il modo interattivo 175 ha controllato le fasce, il trascinamento, il puntatore, i quattro passaggi con clic fisici e l'ingresso in L12. Log in %TEMP%/blackdahlia-live-cursor-7w6eleb_.
- La build Release x64 di lavoro scummvm-l20-3375890acfcb4857a67822e92b4ef493.exe ha superato rilevamento, modi 7, 8, 10, 20, 28, 51 e avvio da salvataggio, con log in %TEMP%/blackdahlia-tests-262529321f474807949c5ed004aadc87. Il pacchetto del checkpoint ha ripetuto rilevamento, la prova dei limiti del modo 8 e le due prove col mouse. Log diagnostici in %TEMP%/blackdahlia-tests-99207d11b3034525a3f1ba57c7e4c759.

## Partita continua da L08 al filmato finale

- Il modo 168 riparte da blackdahlia.051. Sceglie gli argomenti annidati di Ike, percorre il corridoio e le quattro viste della finestra, prende la chiave e torna dalla scala antincendio. Raggiunge il panorama della stazione L14 e scrive .050.
- Il modo 169 legge l'armadietto 37, ottiene lettera e ricevuta e torna all'albergo. Dopo CIN608B e i colloqui con Maxwell e Alice, due viaggi eseguono WMAP12 e consentono il ritiro del lasciapassare. Scrive .049. Il modo 170 riparte da .049, segue Wellington e Alice, completa gli indizi di L17 e L18 e risolve il bastone P67 e il telegramma P68. Scrive .048.
- Il modo 171 risolve P73, conserva le impostazioni del telescopio, attraversa il trasferimento verso la casa, salva e ripristina il timer dell'incendio, prende la chiave e risolve P76. Scrive .047 in L22/N1. Il modo 172 carica quel salvataggio, riproduce 4906 fotogrammi della sequenza P77 fino al mirino, esegue il colpo vincente attraverso il controllo del bersaglio e riproduce tutti i 2331 fotogrammi di CIN623. Il log registra shoot_dahlia e win_the_game.
- La sequenza 168–172 ha usato scummvm-l20-4e8536a62fb04b1db86bf46eb4767c01.exe. Log in %TEMP%/blackdahlia-tests-455289012c38434ea90581d380a924f6. Le copie di .050, .049, .048 e .047 in D:/ScummVM-BlackDahlia-Build/checkpoints sono state confrontate tramite hash. I salvataggi da .076 a .047 provengono dal percorso collegato iniziato con il modo 123 e le risorse dell'apertura originale.
- La build Release x64 del checkpoint scummvm-l20-b9d5da8a6950420e99c5b4a99f944306.exe ha verificato il rilevamento, i modi 7, 20, 98, 102, 107, 109 e 113 e l'avvio da salvataggio. La build precedente scummvm-l20-6a62a40330874ccfaba887dd414569c0.exe ha completato il modo 9 con tutti i filmati introduttivi in %TEMP%/blackdahlia-tests-99207d11b3034525a3f1ba57c7e4c759.

## Ripetizione dei panorami animati

- I panorami Smacker avanzano ogni 100 ms come nel PE a 0x40d590. C09S2 e C22S1 ricominciano dal primo fotogramma. Quando è presente il raccordo, il ciclo successivo parte dal secondo fotogramma, dato che il raccordo ha già mostrato il primo. La modifica riguarda le viste panoramiche.
- Build Release x64 scummvm-l20-b79e489f867c4b1f8c2e7d876733d092.exe. Il modo 28 ha verificato 31 fotogrammi in due cicli di C06S2A. Il modo 177 ha verificato 60 fotogrammi per ciascuna delle due risorse senza raccordo. Rilevamento, modi 7, 8, 20 e avvio da salvataggio in %TEMP%/blackdahlia-tests-481c44c4347d49a6b508033f385309fb.

## Finale con il mouse e rientro nel menu originale

- La prova Windows --finale-save ha caricato blackdahlia.047 dalla partita continua avviando ScummVM normalmente. Il mouse ha girato il primo panorama, raggiunto la seconda vista e aperto P77. Il mirino originale è diventato attivo al fotogramma 4905 e si è spostato tra i due punti misurati. Il clic reale ha aperto il ramo vincente al fotogramma 4915.
- Sono stati riprodotti tutti i 2331 fotogrammi di CIN623 e il gioco ha riaperto MAINMENU.SMK con i suoi sei hotspot. Build Windows d8d105e. Log in %TEMP%/blackdahlia-live-cursor-u5vermr_. Il test riprende dalla copia di blackdahlia.047 in D:/ScummVM-BlackDahlia-Build/checkpoints.

## Allineamento delle aree cliccabili di telefoni e documenti

- I dettagli di scena usano l'origine AGES (20, 90) per puntatore, clic e uscite. L'origine è indipendente dalle dimensioni dei PCX e dei fotogrammi trattenuti. Gli inserti Smacker del disco telefonico seguono la stessa origine. Le pagine dell'inventario conservano la loro trasformazione locale. Il confronto con il PE italiano è in docs/ages-expressions.md.
- La prova Windows con SDL Surface ha aperto dai punti visibili il rapporto e la cartolina di Finster, verificato il puntatore in entrambe le immagini e controllato due ritorni alla pagina. Log in %TEMP%/blackdahlia-live-cursor-vh7x2zlj.
- La prova reale del telefono di C06B ha ignorato il clic sopra il disco e registrato tutti e sei i clic sui numeri visibili, incluso il 2 ripetuto. Ha aperto il campo di risposta. Il focus è passato a un'altra applicazione prima della prova live della risposta. Il modo 23 ha completato entrambe le risposte e lo sblocco di C07B. Log dei clic in %TEMP%/blackdahlia-live-cursor-o39lre7b.
- La build Windows Release x64 ha superato rilevamento, modi 7, 12, 18, 20, 23, 34, 36, 39, 79, 89 e 108 e avvio da salvataggio. I log sono in %TEMP%/blackdahlia-tests-5fa5d187878847f8b1528c5874027fab, %TEMP%/blackdahlia-tests-3c39504e71474cb692a001cd0f39449b, %TEMP%/blackdahlia-tests-187a51394a3d416b843357fe744109ea, %TEMP%/blackdahlia-tests-11ac1ce3a4ca43f3ba64a26fa3e87e5c e %TEMP%/blackdahlia-tests-3856bb84c87043caab65968d11cdce00.

## Oggetti interattivi e rendering dell'inventario

- Le anteprime eseguono INIT, ACTIVE e gli hotspot locali di INVENTOR.AEX, inclusi i trasferimenti tra immagini e filmati. Il renderer riserva i colori dei comandi e usa le voci disponibili per i colori effettivi dell'oggetto. Le clip Smacker e IAVF sono composte nel riquadro di 500×452 e mantengono l'ultimo fotogramma. L'elenco si aggiorna alla raccolta di un oggetto. I flag di impaginazione restano locali all'anteprima.
- Il modo 178 ha verificato il rilascio anticipato dell'impugnatura, l'apertura a fine trascinamento, il prelievo della chiave, la cassetta e il recupero dei due oggetti, il distintivo, l'invito, la foto, i fiammiferi, le sette pagine del fascicolo di Santini, il manufatto, la cianografia, la ricevuta e la lettera di Collins. Log in %TEMP%/blackdahlia-tests-dd3700b5fba84cde9470e30ed15876e1.
- Il confronto sul desktop Windows ha verificato i pixel della pagina iniziale entro la quantizzazione RGB565, il puntatore, i limiti di scorrimento e i cambi di pagina di cinque oggetti. Le prove col mouse hanno controllato anche l'elenco, il rifiuto dell'uso, il sacco di rune e il rientro. Log in %TEMP%/blackdahlia-live-cursor-hr5gsqp8, %TEMP%/blackdahlia-live-cursor-71uvnstk e %TEMP%/blackdahlia-live-cursor-cwjip5lf.
- I modi 7, 12, 20, 24, 34, 37, 38, 39, 107, 108 e 119 hanno superato le regressioni. I gestori originali dedicati a P26 e P47 e la navigazione dalla cianografia restano da integrare.

## Rilascio del mouse durante il filmato della rotazione

- JPSPINEE consuma gli eventi del mouse durante la riproduzione, compreso il rilascio del tasto che aveva avviato il trascinamento. Il panorama e il puntatore vengono ripristinati al termine.
- Il modo 179 ha messo in coda un rilascio prima di entrare nel riproduttore usato dal panorama. La build Windows ha completato il filmato originale in circa 14 secondi. Rilevamento e modi 7, 121 e 179 riusciti in %TEMP%/blackdahlia-tests-47076d5e096d49dba7443310c7b5e06f.
- La prova Windows con il mouse ora rilascia il tasto appena il filmato parte in ciascuna direzione. La finestra di test ha perso il focus durante i tentativi sul desktop. I modi 8, 10 e 20 e l'avvio da salvataggio sono riusciti in %TEMP%/blackdahlia-tests-e5e9a247502a4efaa74b84987d33df48.
- Il modo 9 ha completato l'introduzione originale e i tre filmati successivi fino al primo panorama. Log in %TEMP%/blackdahlia-tests-5d0ae0ade8524f368f0a9e66681a344f.

## Etichette sotto il puntatore nei documenti AGES

- Il runtime dei documenti legge il testo localizzato dal record HOTSPOT. Mostra il riquadro sotto il puntatore con SMALL.FNT e conserva il punto di aggancio del cursore. Al cambio di area, ricalcola l'etichetta dalla regione effettivamente selezionata. Le aree senza testo conservano il puntatore semplice.
- La prova Windows con SDL Surface ha verificato il bordo, il testo, il movimento e la scomparsa di «Chiedi di Finster» e «Chiedi del detective» nel rapporto italiano. Ha inoltre aperto rapporto e cartolina e controllato entrambi i ritorni alla copertina. Log in %TEMP%/blackdahlia-live-cursor-2d12pjwk.
- La ricostruzione del formato e della composizione del puntatore è documentata in docs/ages-expressions.md. Dopo questo checkpoint, il prossimo confronto delle etichette fuori dalle viste documentali parte dal ramo del mouse a 0x44ee7c del PE italiano.
- La build separata Windows Release x64 ha superato il rilevamento automatico e i modi 7, 12, 34 e 39. Log in %TEMP%/blackdahlia-tests-35ef607646ce46a79f322b22ad8780b0 e %TEMP%/blackdahlia-tests-88d1b21f716b4f1bb36fb5efb772a100.

## Censimento delle etichette AGES

- Nei 122 script italiani, il censimento di tools/census-ages.py trova 234 hotspot con etichetta in 28 blocchi. La tabella in docs/ages-expressions.md distingue i 206 record dei dettagli dai 28 delle scene.
- Il controllo del codice conferma che fascicolo di Winslow, cassetti di L03 e dettagli degli armadietti di L14 passano dal renderer già usato per Finster. Resta il collaudo visivo di questi tre casi. L'integrazione nelle scene deve ripartire dagli otto blocchi di C30A, C30B, E11, L05 e L14.

## Etichette nelle scene esplorabili

- Il porting legge le etichette delle 28 aree di scena oltre a quelle dei 206 dettagli. Condivide SMALL.FNT e la composizione del puntatore tra panorami e documenti. Il testo segue la proiezione e le aree abilitate, si nasconde durante il trascinamento e si aggiorna al rilascio o al ritorno da un dettaglio.
- La prova Windows del modo 180 ha verificato la resa del riquadro di 033–038, la scomparsa durante la rotazione, le etichette 037 e 038 nel dettaglio e il ritorno al corridoio. Il modo 181 ha trovato «Lascia» nella scena di Cassandra. Il modo 182 ha trovato «Entrato qui» sulla porta di E11 già visitata e ha verificato l'assenza del testo sulla porta successiva. Il modo 67 ha ripetuto entrambe le etichette del rapporto e l'apertura dei due dettagli. Log in %TEMP%/blackdahlia-live-cursor-al3wqc69, %TEMP%/blackdahlia-live-cursor-0s4rfapb, %TEMP%/blackdahlia-live-cursor-kstd_41k e %TEMP%/blackdahlia-live-cursor-z68a566u.
- Il censimento dei dati italiani conferma 234 record con testo in 28 blocchi. Il confronto visivo delle altre edizioni e delle viste rimanenti è registrato in TODO.md.
- La prova Windows del modo 180 ha dato lo stesso esito anche con OpenGL. Log in %TEMP%/blackdahlia-live-cursor-0efl5j6t.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 8, 9, 10, 12, 20, 34, 39, 54, 94, 103 e 179 riusciti. Log in %TEMP%/blackdahlia-tests-aaf04c49343748849d59758db6527a65, %TEMP%/blackdahlia-tests-1d64d5d505a5440da43d15a01936c62e, %TEMP%/blackdahlia-tests-f3c3db4b7fef42bca5300f9d2a091c2c, %TEMP%/blackdahlia-tests-60934bb759df46859d5fe251de85ac7a, %TEMP%/blackdahlia-tests-4266eb4941214d19bc3577979ebb7359 e %TEMP%/blackdahlia-tests-94e5b749815344daa232266a1313d1eb.

## Impugnatura del revolver nell'inventario

- L'inventario disegna lo sfondo a (0,0), i fotogrammi dell'impugnatura a (48,140) e la maschera interattiva a (48,141), come nel PE italiano. La correzione elimina la seconda sagoma visibile sopra l'impugnatura e riallinea l'area da trascinare.
- La prova Windows del modo 183 ha confrontato tutti e sei i fotogrammi e le pagine INV0A e INV0B con i PCX originali entro la quantizzazione RGB565. Ha verificato la presa, il rilascio anticipato, l'apertura completa e la raccolta della chiave. Log in %TEMP%/blackdahlia-live-cursor-q6ehj4ir.
- Le prove Windows dell'inventario hanno verificato anche le pagine, il puntatore, i pulsanti di scorrimento, la selezione degli oggetti e il rientro. Log in %TEMP%/blackdahlia-live-cursor-uzs218n1 e %TEMP%/blackdahlia-live-cursor-3eqgkt9u.
- Build Windows Release x64, rilevamento automatico e modi 7, 34, 39 e 178 riusciti. Log in %TEMP%/blackdahlia-tests-26b12bb042f44087bf4280ab8997e422 e %TEMP%/blackdahlia-tests-eda1ed109c144c7ca20bf2163e53ce38.

## Sicura e sportello dell'ufficio

- C02A e C02B eseguono il segnale di inventario della sicura nel dettaglio originale dello sportello. Una volta aperto, lo stato AGES permette di rientrare dal panorama e di consultare di nuovo i due documenti.
- La prova Windows del modo 184 verifica il rifiuto del revolver, l'uso della sicura dalla barra, l'apertura dell'inventario con il tasto rimappato, entrambi i documenti e la riapertura. Il modo 185 verifica entrambe le versioni dello sportello e ripete l'accesso a entrambi i documenti. Log in %TEMP%/blackdahlia-live-cursor-ph4umyks e %TEMP%/blackdahlia-tests-4de7e36208e3422997f790730c6b3508.
- L'audit dei 18 blocchi con segnali di inventario è documentato in docs/ages-expressions.md. Il checkpoint seguente completa E08MID1 e E10Z3.
- Build Windows Release x64, rilevamento e modi 7, 16, 34, 39, 103, 108 e 185 riusciti. Log in %TEMP%/blackdahlia-tests-4de7e36208e3422997f790730c6b3508, %TEMP%/blackdahlia-tests-806a866251e643c6a188ba959c84195c, %TEMP%/blackdahlia-tests-3bcaa5a82dc7450c8b8c560a61683c28 e %TEMP%/blackdahlia-tests-7c76b93124064a5c92e092cda12db9e4.


## Manufatto E08 e pezzi di roccia E10

- E07 permette di raccogliere il manufatto. E08 lo accetta dall’inventario, apre la cavità e registra la nota delle rune. E10 permette di prendere i dodici pezzi, esaminarli nell’inventario e usarli nella vasca P47. La vasca carica le risorse originali, gestisce la collisione fra i pezzi e conserva la loro posizione dopo l’uscita e nei salvataggi. Al completamento riproduce JP410A e registra la nota 330.
- Il modo 186 ha verificato raccolta, sequenze originali, note e ritorno a E07. Il modo 187 ha eseguito il trascinamento con il mouse, ha chiuso P47 con Esc, lo ha riaperto dalla vasca e lo ha risolto. Il modo 188 ha verificato l’uso del manufatto dall’inventario e un clic sulle rune con riproduzione integrale di JP408B. Log delle prove con il mouse in %TEMP%/blackdahlia-live-cursor-dji_y96n e %TEMP%/blackdahlia-live-cursor-ghl2grj6.
- Il modo 20 include il salvataggio e il ripristino delle coordinate P47. Compilazione Windows Release x64, rilevamento, avvio da salvataggio e regressioni dei modi 7, 20, 34, 39 e 185 riusciti. Log in %TEMP%/blackdahlia-tests-67b1579db5c3415095f5547ca934eeb7 (include il modo 186) e %TEMP%/blackdahlia-tests-2d291081bd6240518d2f73980f38131a.
- Le semantiche di P47 e i relativi indirizzi del PE italiano sono in docs/ages-expressions.md. La prova automatica entra nei due ambienti tramite il runtime dei trasferimenti. Resta il confronto visivo con l’eseguibile originale e il collaudo continuo a partire dalle porte nella cripta E07.


## Foglio sopra il revolver nel cassetto P0

- Il cassetto si apre con il foglio in primo piano alle coordinate originali. Un clic apre la lista. Il trascinamento muove il foglio lungo la traiettoria diagonale originale e il rilascio mantiene la posizione. La raccolta richiede che il puntatore cada nella parte scoperta della zona interattiva del revolver.
- Il modo 16 verifica il blocco della raccolta con il foglio fermo, il trascinamento, il flag 100 e la ripresa della sequenza AGES. Il modo 189 verifica con il mouse il primo piano, il ritorno al foglio fermo, il cambiamento dei pixel sopra il revolver e la raccolta. Log in %TEMP%/blackdahlia-live-cursor-2pfr7sbq.
- La build separata Windows Release x64 ha superato il rilevamento e i modi 7, 11, 16 e 178. Log in %TEMP%/blackdahlia-tests-2d474bc5847c48eeabdec412be526f2d. La prova continua 120 ora simula lo spostamento prima della raccolta. Restano da verificare le altre raccolte nei cassetti animati, indicate in TODO.md.


## Ritaglio del foglio nel cassetto P0

- Il disegno e la presa del foglio sono ritagliati ai bordi dell'immagine originale del cassetto. Il modo 189 ha riprodotto lo sconfinamento nella build precedente e verifica ora che i quattro margini restino neri a riposo, durante il trascinamento e dopo il rilascio, fino alla raccolta. Prove riuscite con SDL Surface e OpenGL. Log in %TEMP%/blackdahlia-live-cursor-lituul96 e %TEMP%/blackdahlia-live-cursor-g4deixq8.
- Build Windows Release x64, rilevamento e modi 7 e 16 riusciti. Log in %TEMP%/blackdahlia-tests-ea6edb6074c44c43aca22cc0ec4607e0. Per altre interazioni dei cassetti riprendere da TODO.md.


## Foto evidenziate nelle mappe

- Tutte le mappe usano il caricatore PBM con righe allineate a due byte per le foto evidenziate e per le sovrapposizioni degli sblocchi. Il censimento dei dati italiani ha trovato 83 BBM, 40 con larghezza dispari. Il caricatore mantiene dimensioni e trasparenza originali, prima della composizione e dell'illuminazione.
- Il modo 190 ha confrontato più di 3.000 pixel opachi di Sullivan, Finster e del bar con le rispettive BBM. Tutti i campioni concordano entro la quantizzazione video con SDL Surface e OpenGL. Log in %TEMP%/blackdahlia-live-cursor-62yps3hz e %TEMP%/blackdahlia-live-cursor-g9jglls_.
- La build separata Windows Release x64 ha superato il rilevamento e i modi 7, 13, 19, 30, 50, 56, 90 e 98. Log in %TEMP%/blackdahlia-tests-5ec536062b334715931e832d5c3b967e, %TEMP%/blackdahlia-tests-bd64397ba52d48b0b3cd6a02851aee2b, %TEMP%/blackdahlia-tests-6d3eec10586d428c8ad90e189c747157 e %TEMP%/blackdahlia-tests-24f7deb2bedf4dd684483ea57c02b18c. Resta il confronto visivo dell'illuminazione con l'eseguibile originale in tutte le varianti.


## Reticolo e texture del sacco di rune P2

- La gemma vuota mostra il reticolo di GEM.GS. Il colore delle linee proviene da BG.RTP e il telo resta visibile fra gli spigoli. La profondità usata per agganciare i tasselli è indipendente dai pixel disegnati. Il cappuccio e i 24 frammenti restano opachi.
- Ogni faccia decorata del frammento usa assi coerenti per tutti i triangoli. Le texture BOT da 128×64 contengono due copie del simbolo e il renderer ne campiona una. Il confronto con la [schermata originale](https://questzone.ru/showpic.php?solutions/pics/dahliaj_31.jpg) conferma il reticolo e la disposizione dei simboli sulle facce. Resta la verifica della luce e del campionamento agli stessi angoli nell’eseguibile originale.
- Il controllo della build precedente trova 9 pixel di telo e nessuna linea nel campione centrale, come atteso per la faccia piena errata. La build corretta ha superato i controlli del reticolo, di quattro simboli campione, della rotazione e del trascinamento con SDL Surface e OpenGL. Log in %TEMP%/blackdahlia-live-cursor-lucgslfg, %TEMP%/blackdahlia-live-cursor-ts5gb7r7 e %TEMP%/blackdahlia-live-cursor-86ri_wzk.
- La soluzione con tutti i 24 trascinamenti reali è riuscita in %TEMP%/blackdahlia-live-cursor-36dxivj_. Build Windows Release x64, rilevamento, modi 7, 20 e 75 e avvio da salvataggio riusciti in %TEMP%/blackdahlia-tests-d2da13e0676144f3ba4a2c537c37c5fa.
- Il modo 74 sulla build pubblicata ha ripetuto il percorso di E13, l’uso della gemma, la raccolta del pugnale e l’ingresso in E14 dopo CIN414A. Log in %TEMP%/blackdahlia-tests-6ad78f549cef49308d3e67e90e499c5a.


## Orientamento delle rune montate in P2

- Nei dati italiani la normale della faccia decorata del tassello sciolto punta quasi nel verso opposto alla normale della sua sede. Per il tassello montato il renderer usa il contorno della sede in `GEM.GS` e proietta la texture originale lungo i suoi assi esterni. Il reticolo resta visibile nelle sedi vuote. Le posizioni salvate e la soluzione ciclica sono invariate.
- La build separata Windows Release x64 ha superato il rilevamento, l’avvio da salvataggio e i modi 7, 20 e 75. Il modo 75 ruota ciascuna delle 24 sedi verso la camera e verifica che al suo interno si vedano i pixel dorati del tassello, poi risolve P2 con una rotazione diversa da zero. Log in `%TEMP%/blackdahlia-tests-3950957164ea40e88f34a8f568952ea0`.
- Il modo 74 ha verificato l’uso della gemma in E13, la raccolta del pugnale e l’ingresso in E14 dopo i filmati originali. Log in `%TEMP%/blackdahlia-tests-07300280277243cabc0421e87c6759c6`.
- La ripetizione dei 24 trascinamenti sul desktop Windows è da completare con la finestra di ScummVM in primo piano. Il test si è fermato quando ha perso il focus.
- Gli indirizzi dell’aggancio nell’eseguibile italiano e il metodo di proiezione sono in `docs/ages-expressions.md`. Per il confronto con l’originale restano la luce sulle facce e la fedeltà della rotazione a piccoli incrementi.

## Bersagli del deposito C10B

- I rettangoli AGES usano la finestra standard di 600 × 300, con origine a (20, 90). Usare invece l'angolo del filmato centrato spostava le aree interattive di 76 pixel verso l'alto. L'origine è stata verificata a `0x411102–0x411121` nell'eseguibile italiano. La maschera animata P9 usa l'origine del filmato a (20, 14), come indica il callback a `0x41ea78`.
- Le verifiche di C10B usano punti sulla valvola e sulla bottiglia nei fotogrammi originali. In precedenza usavano il centro dell'area calcolata dallo stesso codice, quindi accettavano lo sfasamento. Per le altre verifiche del deposito riprendere da TODO.md.
- Build separata Windows Release x64, rilevamento e modi 7, 29, 129, 134 e 135 riusciti. I due percorsi arrivano a C12A dopo i filmati originali. Sono verificati anche la scadenza senza clic e l'esaurimento delle munizioni. Log in `%TEMP%/blackdahlia-tests-29c1ea4fc08f4c9bb92ac3ffed3f0927`, `%TEMP%/blackdahlia-tests-e0826ed3e7e04bb1b912bf7d5a5e655e`, `%TEMP%/blackdahlia-tests-325e7b12ac92438690f939f4391ff48a` e `%TEMP%/blackdahlia-tests-fd8e56114a8e4092a9ea3b4d3d5071a2`.

## Righe dei filmati interlacciati

- La libreria italiana scrive 148 righe alterne in BS101A.SSK e CIN110B.SSK. Il decodificatore condiviso di ScummVM raddoppia ciascuna riga e il motore applica ora la presentazione a righe alterne ai filmati di scena SSK e ai segmenti IAVF. Il test confronta anche un fotogramma progressivo che mantiene le sue 452 righe.
- Gli indirizzi, l'impronta della DLL originale e la prova con il buffer sono in `docs/ages-expressions.md`. Restano da confrontare eventuali blocchi di compressione indicando il filmato e il fotogramma.
- Build Windows Release x64, rilevamento e modi 6, 7, 9, 127 e 179 riusciti. L'apertura ha completato i 16 segmenti IAVF e i tre filmati SSK prima del rientro nel panorama. Il censimento verifica 41 file IAVF e 86 segmenti. Log in `%TEMP%/blackdahlia-tests-25e03b8df06f4d41a8d49fd60762ee21`, `%TEMP%/blackdahlia-tests-ca0ffe5c455548b0939a98b849006bf1` e `%TEMP%/blackdahlia-tests-1124663b31da4cba8247a0e2a49c6445`.

## Ripristino della resa dei filmati

- Ritirata la composizione con righe nere alternate dopo il riscontro visivo dell'utente. Il codice del motore coincide con `d146794`, la build Windows già distribuita con la correzione del deposito. Il collegamento di avvio è stato riportato a quell'eseguibile. La segnalazione iniziale degli artefatti rimane aperta.
- Rilevamento e modi 6, 9, 127 e 179 riusciti sulla build ripristinata. Log in `%TEMP%/blackdahlia-tests-8805323a5405439f99bc588c2eff02b0`, `%TEMP%/blackdahlia-tests-a82de39d0f7e4e96a80731f1366b78a1` e `%TEMP%/blackdahlia-tests-acf5355fad104269a8c3c003df7d71b4`.

## Meccanismo della cassetta P14

- Selezionare la cassetta chiusa mostra il meccanismo P14. Il porting legge le maschere, i fotogrammi e i suoni da PUZZLE.PL e riproduce le interdipendenze tra ruota, camino, assi e porte desunte dal PE italiano. L'ultimo nottolino sblocca il filmato originale. La raccolta separata dei due oggetti resta gestita da INV18. Il completamento viene conservato nel flag 223. Per i salvataggi precedenti valgono le acquisizioni già registrate.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 20, 34, 39 e 178 riusciti. La prova 178 tenta la raccolta con la cassetta chiusa, risolve con eventi del puntatore e verifica entrambi gli oggetti. I modi 34 e 39 proseguono con le serrature e i rispettivi indizi. Log in `%TEMP%/blackdahlia-tests-f4f13e704d48449cb03f01b3c801fa8c`, `%TEMP%/blackdahlia-tests-712ba4794cb3494f83156f7af2544842`, `%TEMP%/blackdahlia-tests-642d668fc8b84ee79fce1f540a595623` e `%TEMP%/blackdahlia-tests-13b6a59f3da24bf5b0ea5209ed910dcd`.
- Per riprendere il confronto dei fotogrammi intermedi e della sincronizzazione dei suoni, usare gli indirizzi in `docs/ages-expressions.md` e la prova 178.

## Evidenziazioni della barra di gioco

- Le otto righe di TB1–TB8.BBM iniziano a (14, 21) rispetto al pannello TB0.BBM, come nel PE italiano. La correzione applica la stessa origine alle zone di clic.
- La prova Windows ha riprodotto lo sconfinamento nella build precedente e verificato tutte le evidenziazioni e il clic al bordo dell'Agenda con SDL Surface e OpenGL. Log in `%TEMP%/blackdahlia-live-cursor-ke5xki3t`, `%TEMP%/blackdahlia-live-cursor-v6pw48rv` e `%TEMP%/blackdahlia-live-cursor-n2envh8z`. Build Windows Release x64, rilevamento, modi 7, 20 e 121 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-0faa98f01ecc402cbfc237850d021bb4`.

## Cursore del volume musica

- Il pomello di OPTION2.BBM segue la guida originale di OPTION1.BBM per 150 pixel. Il trascinamento conserva il punto di presa e raggiunge i due estremi anche fuori dalla guida. Il mixer riceve il volume durante il trascinamento e ScummVM salva il valore alla chiusura di Opzioni.
- SDL Surface e OpenGL hanno verificato l'allineamento ai due estremi, la presa senza salto, il mixer a 0 e 256 e il salvataggio di un valore intermedio. Log in `%TEMP%/blackdahlia-live-cursor-0yc7x21p` e `%TEMP%/blackdahlia-live-cursor-aj_mx525`. Build Windows Release x64, rilevamento, modi 7, 20 e 121 e avvio da salvataggio riusciti in `%TEMP%/blackdahlia-tests-d4ada44948344da581172e733db3ea13`.

## Riuso della chiave nel loft di Louie

- Nel salvataggio di C16A il flag 179 marcava la chiave in uso anche dopo l'annullamento di P15. All'apertura della serratura viene rimosso il riferimento rimasto nei vecchi salvataggi se la chiave è presente e il dente è ancora nel cassetto. Il tentativo corrente conserva il riferimento soltanto dopo la raccolta. I salvataggi personali sono stati consultati in sola lettura.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 20, 33 e 34 riusciti in `%TEMP%/blackdahlia-tests-6ab3c354f4754030a8dbf5fc81774765`. Il modo 191 con SDL Surface ha verificato l'annullamento con Esc, il secondo uso dalla barra originale e la raccolta del dente con il mouse. Log in `%TEMP%/blackdahlia-live-cursor-a8l8lyjg`.
- Il modo 39 ha verificato anche la seconda chiave e l'invito in C19A. Log in `%TEMP%/blackdahlia-tests-2e1964c8a55c4500aadd2d2c59ab8340`.

## Sopraluce della porta 23C

- Nel panorama C18A/N2 il clic raggiunge il record AGES `0x087d`. La verifica preliminare azzerava la copia del flag 108, quindi la seconda valutazione sceglieva un ramo diverso prima di assegnare il gestore. Ora il motore usa il primo esito per il dispatch e avvia il ramo originale con JP218E e la transizione a C19A.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 8, 19, 20, 30 e 50 riusciti. Log in `%TEMP%/blackdahlia-tests-da39420cb2054f6886da12473d6bbb17` e `%TEMP%/blackdahlia-tests-9abddbd2d833465a9896906258c8b3fa`.
- La prova con il mouse su SDL Surface ha riprodotto JP218E per tutti i 198 fotogrammi ed è entrata in C19A partendo da una copia del salvataggio della segnalazione. Log in `%TEMP%/blackdahlia-live-cursor-2roizohf`.
- Il modo 37 ha completato JP218C, la raccolta dal carretto e JP218E fino a C19A. Scrive `blackdahlia.076` subito dopo la raccolta. La prova del clic su SDL Surface è riuscita anche da questo slot. Log in `%TEMP%/blackdahlia-tests-584e32a8c3974f1f9935e8027da4c9a7` e `%TEMP%/blackdahlia-live-cursor-vfcwlmus`.

## Puntatore nelle schermate statiche

- Al ritorno dal disco telefonico la cabina C06B poteva mantenere il puntatore dell'hotspot precedente fino al prossimo movimento. La cabina, il disco e le schermate statiche di trasferimento selezionano ora l'icona dalla posizione corrente usando la stessa geometria dei clic.
- Nel fascicolo di Finster, SDL Surface e OpenGL hanno verificato il movimento del puntatore, le due etichette e l'apertura e chiusura di rapporto e cartolina. SDL Surface ha verificato anche le pagine dell'inventario e le quattro viste della finestra L11. Per le fasce di L11 il test tiene conto della quantizzazione RGB565. Log in `%TEMP%/blackdahlia-live-cursor-o41p84e5`, `%TEMP%/blackdahlia-live-cursor-_n2fr17w`, `%TEMP%/blackdahlia-live-cursor-ayl19e5h` e `%TEMP%/blackdahlia-live-cursor-7pr4eawf`.
- La regressione interattiva ha riprodotto l'icona errata sulla build precedente e ha verificato il ripristino senza muovere il mouse e il movimento visibile sul disco con SDL Surface e OpenGL. OpenGL ha completato la risposta digitata e verificato lo sblocco di C07B. Log in `%TEMP%/blackdahlia-live-cursor-1g25nin0`, `%TEMP%/blackdahlia-live-cursor-lg273jf1` e `%TEMP%/blackdahlia-live-cursor-17c7afol`.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 12, 18, 19, 20, 23, 34, 36, 39, 49 e 89 riusciti. Il modo 49 ha completato la transizione dalla cartolina di CD3A fino al panorama C30A. Log in `%TEMP%/blackdahlia-tests-a5487af0069e42f096105dd476c4497f`, `%TEMP%/blackdahlia-tests-f9341559671a46688be513fc63fde834`, `%TEMP%/blackdahlia-tests-5d5ba7b0bb4a444a927f42ae3cfef923`, `%TEMP%/blackdahlia-tests-b71a329a1112451689bf75ec8a6a6a2f` e `%TEMP%/blackdahlia-tests-f54e0544f1904987939244ca65c2de86`.

## Censimento delle schermate statiche e aggiornamento del puntatore

- `tools/census-ages.py --static-cursors` percorre tutti i 122 script italiani e trova 686 blocchi che usano immagini fisse, con 1.671 hotspot. Verifica gli otto file BBM dei cursori numerati referenziati. Il cursore 24 di C10B è personalizzato e il valore 65535 in E05 è esterno alla numerazione BBM. Per riprendere il confronto visivo delle singole schermate, rigenerare il report con il percorso `BDAHLIA/SCRIPT`.
- La barra, l'Agenda, la Guida, il raccoglitore dei salvataggi, la valigia P7, il tavolo P8 e i cassetti P21 aggiornano l'icona dopo i cambi di vista o stato, anche a mouse fermo. Lo stesso vale dopo la chiusura o l'avanzamento meccanico di P29, P32 e P34. La serratura del cassetto C16A ricava icona e uscita dallo stesso hotspot AGES.
- Collaudi desktop di barra, taccuino, guida, annullamento, ripristino, sovrascrittura e chiave P15 in `%TEMP%/blackdahlia-live-cursor-qpft86dt`, `%TEMP%/blackdahlia-live-cursor-jhb_e86r` e `%TEMP%/blackdahlia-live-cursor-_5y2j7q4`. Le prove dell'inventario, del foglio P0 e delle viste di L11 sono in `%TEMP%/blackdahlia-live-cursor-ql3cykwj`, `%TEMP%/blackdahlia-live-cursor-4tlsbglt` e `%TEMP%/blackdahlia-live-cursor-uv1op7xl`.
- Le prove col mouse di P29, P32 e P34 verificano lo spostamento del puntatore e il completamento degli enigmi. Log in `%TEMP%/blackdahlia-live-cursor-uxboafu9`, `%TEMP%/blackdahlia-live-cursor-uxbax93g` e `%TEMP%/blackdahlia-live-cursor-7lggpy_n`.
- La build finale ha verificato le otto evidenziazioni della barra e il movimento del puntatore nella Guida, incluso il pulsante di chiusura. Il collaudo del raccoglitore ha completato la conferma di ripristino, l'annullamento, la modifica del nome e la sovrascrittura. Log in `%TEMP%/blackdahlia-live-cursor-z69150kt` e `%TEMP%/blackdahlia-live-cursor-u1t1rcve`.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 12, 20, 22, 25, 34, 39, 49, 121, 142, 146 e 149 riusciti. Log in `%TEMP%/blackdahlia-tests-880d96c4a48e4cceac58a78927b41327`, `%TEMP%/blackdahlia-tests-d3166709e345418fa9dcd1bc6c8deabb`, `%TEMP%/blackdahlia-tests-73380218dd4d4cf78a34f63e0d9bbb94`, `%TEMP%/blackdahlia-tests-f3267b136bca45ea8e77082157705c1a` e `%TEMP%/blackdahlia-tests-954627e60fa24eec9238c446193a4873`.

## Menu di ScummVM con F5

- L'azione di menu della mappa tasti del motore invia `EVENT_MAINMENU`. Il menu nativo usa i salvataggi di Black Dahlia tramite le API condivise di ScummVM. Per le scene senza uno stato serializzabile, ScummVM mostra l'avviso di salvataggio e caricamento non disponibili. La barra originale resta accessibile con Esc e con il tasto destro.
- Il menu sospende la musica, la riproduzione attiva dei filmati di scena e i timer basati sul tempo di gioco. Il formato del salvataggio conserva orientamento, stato e tempo residuo con la stessa struttura.
- Con SDL Surface, F5 ha aperto il menu, scritto un nuovo slot nominato, caricato lo stesso slot dopo la rotazione della camera e ripristinato il fotogramma precedente. La prova parte da una copia dello slot 77 del modo 20. Log in `%TEMP%/blackdahlia-live-cursor-kfiviz14`.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 20, 47, 82, 121 e 179 riusciti. Log in `%TEMP%/blackdahlia-tests-1e868cd2136640db8aa1ecdfcaff7e5f` e `%TEMP%/blackdahlia-tests-c72123e065ae4f95997c0d8c58af1e4d`.
- Il modo 111 ha verificato il ripristino e la scadenza reale dell'incendio. Da una copia del suo salvataggio, dopo 12 secondi nel menu F5, il nuovo slot conservava 119.823 dei 119.997 millisecondi iniziali. Log in `%TEMP%/blackdahlia-tests-ead6e153e58c4963aceb520225c4a2a2` e `%TEMP%/blackdahlia-live-cursor-afuch5bp`.

## Ripresa della musica dopo i filmati

- `MUSIC=FADE` conserva la traccia e applica la dissolvenza durante il filmato successivo. All'uscita il motore ripristina il volume della traccia, indipendentemente dal volume Musica del profilo. Gli indirizzi nel PE italiano e i record di C16A e C19A sono in `docs/ages-expressions.md`.
- I salvataggi che hanno perso BDMUS02 dopo CIN2D1B o CIN2D1C recuperano la traccia nei sei luoghi interessati di P2A. Una copia del salvataggio segnalato è ripartita in C13A con BDMUS02 e un picco audio WASAPI di 0,286. Con la stessa copia la build precedente ha prodotto silenzio. La nuova build ha anche sospeso e ripreso l'audio aprendo e chiudendo il menu F5. Il salvataggio personale ha mantenuto la stessa impronta. Log in `%TEMP%/blackdahlia-live-cursor-_c7ays7z`, `%TEMP%/blackdahlia-live-cursor-dxuk_n2t` e `%TEMP%/blackdahlia-live-cursor-co1nbw2c`.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7 e 20 verificati in `%TEMP%/blackdahlia-tests-5314b16fb9484b3a90043c1dc5284a58`. I modi 127 e 179 hanno completato rispettivamente il colloquio di Helen e il filmato dopo il rilascio del mouse. Log in `%TEMP%/blackdahlia-tests-28142d7b29f44107ae204f3cca7419bc` e `%TEMP%/blackdahlia-tests-471e883c62854d4faf3cefbacf6155b6`. Per proseguire il confronto con l'originale, verificare la curva della dissolvenza e ripetere il collaudo con CIN2D1C.
- Il modo 32 ha riprodotto tutti i 944 fotogrammi di CIN2D1B, verificato che BDMUS02 fosse ancora in riproduzione al volume precedente e completato il percorso fino allo sblocco di C15A. Log in `%TEMP%/blackdahlia-tests-7b55e43136e44af186e64ce86e90260c`.

## Codici degli enigmi

- I 24 codici risolutivi del PE italiano sono attivi nella schermata dell'enigma. Il tavolo P8 carica il preset originale, le rune accettano anche `reset` e la cassetta P14 continua a richiedere la raccolta separata dei contenuti. La guida d'uso è in `docs/puzzle-codes.md`. Gli indirizzi e le semantiche sono in `docs/ages-expressions.md`.
- Il dettaglio di E09 apre P46 con le risorse originali. `blockhead` consegna il flag 244 allo script, che riproduce JP409A e apre il dettaglio successivo. Il confronto visivo delle animazioni e la soluzione manuale integrale restano in TODO.md.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 20, 194 riusciti in `%TEMP%/blackdahlia-tests-03aed03b84104b3b85c65e154c9d00f8`. I modi 22, 34, 39, 75 e 92 hanno verificato il preset della vetrata e i percorsi manuali di cassetta, serrature, rune e cassa del treno. Log in `%TEMP%/blackdahlia-tests-fbf4102204ef48468437f08fe06ddc6a`.
- Con SDL Surface, la prova del modo 195 ha aperto P46 con il mouse, digitato il codice dalla tastiera e verificato i filmati JP409A ed E09MID1 e l'uscita dal dettaglio. Log in `%TEMP%/blackdahlia-live-cursor-o442locd`.

## Accesso al bastone di Wellington

- Selezionare il bastone apre ora P67 nel pannello dell'inventario. Il codice `candycane` sblocca il meccanismo e riproduce INV35WIN. La mappa si raccoglie dal dettaglio originale dopo lo sblocco. Gli indirizzi del selettore italiano sono in `docs/ages-expressions.md`.
- Il modo 196 ha inviato i clic sulla voce di inventario, annullato con Esc, riaperto il bastone e digitato il codice. Ha poi verificato il filmato completo e la raccolta della mappa. Build Windows Release x64, rilevamento, modo 20 e avvio da salvataggio in `%TEMP%/blackdahlia-tests-337c90326b1644259053ebe099ee40cb`. Le regressioni P67 e codici, modi 107 e 194, sono in `%TEMP%/blackdahlia-tests-ec51250091e7460b9422fb8a00612c13`.

## Inventario alla tavola rotonda

- P21 accetta la scorciatoia configurata per l'inventario e la voce Inventario della barra originale. Tornando dall'inventario si ritrovano la stessa faccia, il dettaglio corrente e lo stato dei cassetti. I riferimenti del PE italiano sono in `docs/ages-expressions.md`.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 20, 194 e 197 superati. Il modo 197 verifica l'apertura con I sulla tavola, il clic nella barra dal dettaglio centrale e la ripresa del puzzle. Log in `%TEMP%/blackdahlia-tests-0b12bc9925ab4625b2b6da18fb74a197`.
- Il modo 49 ha completato il reset, la soluzione manuale dei cassetti, la cartolina di CD3A e l'arrivo a C30A con i filmati originali. Log in `%TEMP%/blackdahlia-tests-5d589c080d7344cb9337680a1ad0c87a`.

## Ultimo fotogramma del dialogo di Cassandra

- MC330IB precede il menu Sì/No in C30A. I suoi sette pacchetti SSK in coda sono vuoti. Il decoder di scena mantiene il fotogramma precedente e la palette durante quei sette intervalli. I dati originali restano in sola lettura.
- La build Windows Release x64 ha superato rilevamento, avvio da salvataggio e modi 7, 20 e 198. Il modo 198 confronta i pixel e la palette fino alla fine del filmato. Log in `%TEMP%/blackdahlia-tests-efa72fee7c0d43edb26d6a2cd681d9bb`. I modi 6, 127 e 179 hanno verificato IAVF, il colloquio di Helen e il filmato nascosto. Log in `%TEMP%/blackdahlia-tests-5d0c7dc18aed4b9e96c68b47334858b7`.
- Il modo 9 ha completato la sequenza iniziale fino al panorama C02A. Il modo 138 ha riprodotto MC330IB fino al menu di Cassandra, scelto Sì e attraversato P27 e la sequenza dei pianeti fino a D04A, scrivendo `blackdahlia.066`. Log in `%TEMP%/blackdahlia-tests-5066e07bc886486a903613525aae8484` e `%TEMP%/blackdahlia-tests-8cd31735511c4cd382491542a14f9e24`.

## Portale del primo sogno

- Il clic sul portale di D02S1 apre D02S2 e abilita le quattro viste del passaggio. Il motore usa le regioni, le inquadrature, la luce animata D02LITE con D02.LTB e i campioni vocali del gioco.
- Il modo 200 ha riprodotto CIN3D2A e inviato i clic al normale gestore dei panorami fino al ritorno a D02S1. Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 20 e 200 in `%TEMP%/blackdahlia-tests-81c3e200295744d38d4145a91ca64b61`. Il percorso col mouse sul desktop ha raggiunto tutte le viste interne prima di perdere il focus della finestra. Log in `%TEMP%/blackdahlia-live-cursor-yxfityqv`.
- I modi 8, 10, 57 e 198 hanno verificato proiezione, hotspot, P27, uscita da Saturno e fotogramma finale di Cassandra in `%TEMP%/blackdahlia-tests-49a7463f3ac5405cb5d9ccd2ce1f9a1b`. Il modo 9 ha riprodotto l'apertura fino a C02A in `%TEMP%/blackdahlia-tests-6dd10a4287c3494383555e3d29b1a7e1`.

## Luce animata nel passaggio di Cassandra

- D02LITE ora copre tutta la vista. Ogni campione della maschera illumina un blocco 2×2 e la composizione si ferma ai bordi del panorama. La riproduzione parte dal primo fotogramma quando lo script installa l'effetto.
- Il confronto con il PE italiano ha verificato tutti i 180.000 pixel visibili nei fotogrammi 0, 19 e 59. Il modo 201 controlla gli stessi fotogrammi nel motore e verifica le fasce nere. Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 8, 20, 200 e 201 riusciti in `%TEMP%/blackdahlia-tests-31e575b64e05463d98c6ed2374d6e4f5`.
- Il modo 48 ha verificato anche l'ingresso al museo con la torcia in `%TEMP%/blackdahlia-tests-74549fa4b5b14ebe9ca108a32dee7da6`.

## Rotazione dei simboli di P27

- I simboli sollevati dalla porta del primo sogno riproducono i 30 fotogrammi originali a 15 Hz, con il centro allineato al puntatore e l'indice 4 trasparente. Il pacchetto contiene un ciclo distinto per ciascuno dei dieci simboli.
- Build Windows Release x64, rilevamento, avvio da salvataggio e modi 7, 20 e 55 riusciti in `%TEMP%/blackdahlia-tests-39a1950f06f4485d929ae9eb311b8aa9`. Il modo 55 verifica il ciclo, il ritorno al puntatore, gli scambi e la soluzione. Il modo 57 ha verificato l'ingresso reale in P27 e l'uscita da Saturno in `%TEMP%/blackdahlia-tests-5285429230ef47b18ff993fac1460144`.
- Il modo 29 ha verificato il mirino di C10B, la scadenza del tempo, il colpo valido e l'arrivo a C12A in `%TEMP%/blackdahlia-tests-149fe24d1b9541aabb1c40395ec24e24`.

## Suono di posa dei simboli di P27

- I quattro passaggi udibili sono nella traccia originale P27SPIN. La posa arresta quella traccia e riproduce una volta P27PULL. La rotazione sonora riparte dopo il breve ritardo originale quando il giocatore tiene ancora un simbolo in mano.
- La build Windows Release x64 ha superato rilevamento, avvio da salvataggio e modi 7, 20 e 55 in `%TEMP%/blackdahlia-tests-238bd203b3cf453e8142413931734596`. Il modo 55 verifica che la rotazione parta solo dopo il ritardo, che si arresti alla posa e che rimanga attivo soltanto il suono di posa.
- Il modo 57 ha verificato il passaggio dalla porta al sogno planetario e il ritorno da Cassandra in `%TEMP%/blackdahlia-tests-d548209fa88b4c46a4cd74cf3b78792b`.

## Opzione per la resa video originale

- La scheda Gioco delle opzioni di ScummVM offre «Resa video originale», accessibile anche con F5 in partita. La preferenza è salvata per il gioco e applicata all'avvio del filmato successivo. La modalità ripristina le righe alternate in Smacker e nei segmenti Smacker di IAVF con interlacciamento verticale. La resa predefinita duplica le righe.
- La build Windows Release x64 ha superato rilevamento, avvio da salvataggio e modi 6, 20 e 198 con resa predefinita in `%TEMP%/blackdahlia-tests-65a15f5fd8c04b6f82bf1492fb1f14cb`. I modi 6, 127 e 179 sono riusciti anche con la resa originale in `%TEMP%/blackdahlia-tests-676e897c6fe3438c81c8c0ab634aad0f`. Il modo 6 controlla entrambe le rese per un filmato interlacciato, uno progressivo e un segmento IAVF.
- La prova su desktop ha aperto le opzioni da F5, attivato e disattivato la casella e verificato il salvataggio di entrambe le impostazioni in `%TEMP%/blackdahlia-live-cursor-hs7vgagq`.
- Il modo 9 con la resa originale attiva ha riprodotto l'apertura fino a C02A in `%TEMP%/blackdahlia-tests-0523abcbc4024f419e51d5105a2c995b`.

## Evidenziazione delle scelte di dialogo

- Entrambi gli stili AGES usano SMALL.FNT. Le voci a riposo restano rosse. La voce sotto il puntatore usa glifi neri sul fondo chiaro originale. Il puntatore determina anche lo stato iniziale e il testo è centrato verticalmente nella riga. I due stili condividono la regola di scorrimento oltre tre voci.
- Nell'eseguibile italiano `0x40822a` seleziona entrambi gli stili, `0x45b68e` disegna i glifi tramite le tabelle `0x496368` e `0x49636a` e `0x40332b` imposta il colore 248 dell'evidenziazione. Evidenza REA del renderer `ev_5f14aedaf9b5b0e116f71d88787daec3da48881cc78380987963f56e25bf9618`. Resta il confronto visivo diretto con l'originale in esecuzione.
- Il modo 122 mostra le scelte di Merylo sotto il filmato originale. La prova desktop ha controllato i colori nelle due condizioni, il passaggio del mouse, entrambe le frecce e il clic sulla quarta voce. Catture e log in `%TEMP%/blackdahlia-live-cursor-r9hj_enm` (SDL Surface) e `%TEMP%/blackdahlia-live-cursor-06j6jsuo` (OpenGL).
- La build Windows Release x64 ha superato rilevamento, modi 7 e 20 e avvio da salvataggio in `%TEMP%/blackdahlia-tests-03230c06a4844dbd82e55291f80b6822`.
- I modi 12, 26 e 46 hanno superato le regressioni di Sullivan e Merylo in `%TEMP%/blackdahlia-tests-94e83fbb77d14e6296c8f9e59482b9ee`, con lo stesso renderer e la precedente scena diagnostica del modo 122.

## Anteprima di «Invitato» nell'inventario

- Il menu conteneva già l'oggetto 127. INV27 non ha una risorsa dichiarata in INVENTOR.AEX, quindi la selezione lasciava il riquadro nero. Ora mostra `INV27.PCX`, ridimensionato in proporzione e centrato nel riquadro dell'inventario. I salvataggi esistenti conservano l'oggetto e la selezione restituisce l'identificativo 127.
- Nell'eseguibile italiano il ramo a `0x408b0b` chiama il gestore 3D attraverso `0x43dd59`, evidenza REA `ev_89a4f8a16331944916f09e8bf81ff1cf345e0a40a39919ddb7f163926c7223f7`. Il passo successivo per P26 è ricostruire piegatura e rotazione in `0x43d7a9` usando FOLDING.PL.
- La build Windows Release x64 ha superato rilevamento, avvio da salvataggio e modi 7, 20 e 178 in `%TEMP%/blackdahlia-tests-f202bb1579f043e3bec199269a8972f9`. Il modo 178 passa al distintivo e torna a «Invitato», poi verifica Usa. Il collaudo desktop ha mostrato il foglio in SDL Surface dal salvataggio continuo .064 in `%TEMP%/blackdahlia-live-cursor-ly7hniss`. La prova di scorrimento dell'inventario è riuscita in `%TEMP%/blackdahlia-live-cursor-ax5rmkh5`.
- I modi 34 e 39 hanno completato anche le regressioni della cassetta, del dente e dell'altro invito di C19A in `%TEMP%/blackdahlia-tests-0026363b784d41d5a2918296e68ba36d`.

## Enigma di piegatura P26

- «Invitato» apre il foglio interattivo dentro l'inventario. Il motore disegna i 32 triangoli di FOLDING.GS con le due texture originali. Il mouse capovolge il foglio e seleziona le pieghe. Il lembo si anima e inverte la pila. Si può riaprire l'ultima piega dal bordo, usare U per annullare, Home per ripristinare il foglio e F1 per leggere la guida originale.
- Le prove Windows con il salvataggio v15 del modo 141 hanno verificato la guida, la rotazione, le otto pieghe della soluzione, gli otto contorni gialli, la riapertura, l'annullamento col mouse e con U e il ripristino con Home. Catture e log in `%TEMP%/blackdahlia-live-cursor-0by5tn07` (SDL Surface) e `%TEMP%/blackdahlia-live-cursor-ih4njnyc` (OpenGL). Il comportamento dei lembi sovrapposti nelle pieghe alternative resta da confrontare con l'eseguibile originale. [Sequenza di riferimento](https://www.walkthroughking.com/text/blackdahlia.aspx)
- Build Windows Release x64, rilevamento, modo 7, modo 20 col salvataggio v16 e avvio da salvataggio, e modo 178 riusciti in `%TEMP%/blackdahlia-tests-ba97b593b76d40bbbe68a1ddf5f03a59`. Il modo 56 ha verificato anche la sequenza della porta P35 e l'arrivo a C41A in `%TEMP%/blackdahlia-tests-5136a3a44f654f6ab9058f96b3981e5e`.
- I modi 34 e 39 hanno completato le regressioni di cassetta, dente e invito di C19A in `%TEMP%/blackdahlia-tests-675d1fd3329c487c9a8f308bcfbf2d61`. L'ispezione in sola lettura ha validato entrambe le texture e tutti i 32 triangoli di FOLDING.GS, oltre ai modelli di RUNES.PL.
- I modi 74 e 75 hanno verificato il decodificatore MCG condiviso con P2, la soluzione del sacco di rune, il ripristino delle posizioni e la raccolta del pugnale in `%TEMP%/blackdahlia-tests-4771f495bae84d28a1f0ccf81db1e120`.

## Lembi indipendenti e selezione delle pieghe P26

- Puntatore e clic verificano lo stesso bordo visibile e misurano la distanza dal segmento di piega. Una piega bloccata resta ferma anche vicino all'incrocio con un altro bordo.
- Il clic può riaprire un lembo esposto anche dopo altre pieghe. Il controllo esclude le pieghe dipendenti e verifica che le pile rimanenti corrispondano. L'eseguibile italiano distingue i lembi indipendenti a `0x43d365` prima dell'annullamento. La proiezione ricentra il foglio se una piega ampia lo porta fuori dall'inquadratura iniziale.
- Le prove col mouse dal salvataggio .064 hanno verificato le otto pieghe e gli otto contorni, la riapertura di un lembo indipendente con l'altro ancora piegato, il blocco del lembo dipendente e la rotazione di una piega ampia. Log e catture in `%TEMP%/blackdahlia-live-cursor-mkocsfzv` (SDL Surface) e `%TEMP%/blackdahlia-live-cursor-mn261usx` (OpenGL).
- La build Windows Release x64 ha superato rilevamento, modi 7, 20 e 178 e avvio da salvataggio in `%TEMP%/blackdahlia-tests-61be99cb8bc4429ab6d4f301031efbdf`. Le regressioni 34 e 39 su cassetta, denti e invito di C19A sono riuscite in `%TEMP%/blackdahlia-tests-63d92aea561d44d09623688483c8fb82`.

## Clic sui pannelli della porta P35

- Il passaggio sui sei pannelli cambia soltanto il puntatore. Il tasto sinistro abbassa il pannello sotto il puntatore. Il rilascio sullo stesso pannello registra un passo e un rilascio fuori annulla la pressione. P3A e P3B contengono lo stesso pacchetto P35, verificato con SHA-256.
- Il modo 202 con `--tower-panels` ha verificato l'aspetto a riposo e in pressione, l'annullamento tramite trascinamento e la soluzione col mouse in `%TEMP%/blackdahlia-live-cursor-_vvgsi2w` (SDL Surface) e `%TEMP%/blackdahlia-live-cursor-_tatzji2` (OpenGL). Il confronto con il PE italiano è statico e documentato nelle note AGES.
- La build Windows Release x64 ha superato il rilevamento, il modo 20 con l'avvio da salvataggio e il modo 56 con il trasferimento da C40 a C41A in `%TEMP%/blackdahlia-tests-8cb364f3eddd419085c8dd231eed0f37`. I modi 7 e 13 hanno verificato gli eventi AGES e la prima mappa in `%TEMP%/blackdahlia-tests-0a01cd241b3b4d999e2b85491e88fd29`.

## Volume dei filmati IAVF

- I filmati `.TSH` ora usano il canale Voci come i filmati Smacker. Il cursore Musica controlla le tracce di sottofondo. Il motore conserva il livello inciso nelle tracce PCM originali.
- Con `-MovieAudio`, SDL disk ha registrato silenzio sulla vecchia build con musica a zero e voci attive in `%TEMP%/blackdahlia-tests-f6fedc1fe2cd4eefa6f022bd94d69fa3`. La build corretta ha emesso audio con la stessa impostazione e silenzio con i volumi invertiti, completando il filmato in entrambi i casi.
- La build Windows Release x64 ha superato rilevamento, prova dell'uscita audio e modi 6, 9, 127 e 179 in `%TEMP%/blackdahlia-tests-e120361dd66f46fe8ed8dee849f31133`. Le regressioni includono l'apertura completa, il colloquio Smacker con Helen e il filmato della rotazione riprodotto fino alla fine dopo il rilascio del mouse.

## Parte interattiva del rapporto di Santini

- Lo screenshot corrisponde a C31Z1C.PCX, la terza pagina del rapporto in C31A. Il confronto con gli hotspot AGES e l'eseguibile italiano ha confermato il clic sul testo in alto, il cambio del cursore e l'assenza di un'etichetta. Dopo il clic l'indizio VO331A si disattiva e libera la parte sovrapposta del bordo usato per sfogliare.
- Il modo 203 in SDL Surface ha verificato il puntatore, i due colloqui, le tre pagine, il clic sull'indizio, il ritorno all'indice e i flag 53 e 54. Log in `%TEMP%/blackdahlia-live-cursor-n1wyxnio`. La prova esercita il comportamento già presente nel motore.
- La build Windows Release x64 ha superato rilevamento e modi 7 e 54. Il modo 54 ha verificato tutte le 19 schede, il colloquio su Hess e lo sblocco della torre C40. Log in `%TEMP%/blackdahlia-tests-f7255104116a4771ae33cafe98879936`.

## Bussola di C35B ed E07

- Il decoder toglie il byte di riempimento da ogni riga di COMPASS.BBM. La bussola mostra un solo quadrante da 89×89 nel riquadro originale. C35B applica il riferimento di NEXTNODE come E07. Il calcolo usa il centro proiettato e il perno (45,45) del PE italiano.
- La build Windows Release x64 ha superato rilevamento e modo 204, che confronta l'intero riquadro alle quattro direzioni cardinali e al passaggio per lo zero. Log in `%TEMP%/blackdahlia-tests-53522668589b4625a546ebb2dd8afda8`.
- SDL Surface ha verificato forma e rotazione al caricamento normale di C35B (.063) ed E07 (.059), poi il ritorno alla direzione di partenza. Log e catture locali in `%TEMP%/blackdahlia-live-cursor-4k_qpbp3` e `%TEMP%/blackdahlia-live-cursor-y63uxnf_`. La prova a schermo intero di C35B è in `%TEMP%/blackdahlia-live-cursor-rdk2xbh_`.
- Il modo 148 ha ripristinato la bussola durante le dieci camminate di C35B e ha raggiunto C37B. Log in `%TEMP%/blackdahlia-tests-9a67b835c4cb41cbbb902758cde23060`. I modi 70 e 71 hanno verificato l'ingresso in E07 con torcia e bussola, il ripristino a 300 gradi e l'uscita a E11 in `%TEMP%/blackdahlia-tests-955f918a8ac7435da6b661c78e55f526`.
- Riusciti anche i modi 7, 8, 9, 10 e 20 con apertura completa, panorami, luce dell'ufficio e avvio da salvataggio. Log in `%TEMP%/blackdahlia-tests-41301026090c4f4986ac8ec48be15edf`.

## Apertura in alto nel cimitero C39B

- La grata di C39B/N1 (C39S1.SMK) usa l'evento AGES a `0x08b1`. L'area parte sei righe sopra la sorgente. Il decoder conserva il segno della coordinata come nel PE italiano e limita l'interazione alla parte visibile tramite la proiezione già in uso.
- La prova SDL Surface `--graveyard-grate-save` ha caricato il salvataggio .061, orientato la camera verso la grata e riprodotto tutti i 1243 fotogrammi di CIN339B2.SSK dopo il clic. Log in `%TEMP%/blackdahlia-live-cursor-il28pgk4`. Il modo 153 ha verificato la disattivazione dell'area e il trasferimento successivo a C41B in `%TEMP%/blackdahlia-tests-f27902f7da414d8cb258336f8020574f`.
- Nella build separata MinGW x64 con C++17, il tipo esplicito di alcune azioni AGES risolve l'ambiguità di compilazione GCC senza modificare i dati delle azioni. Restano da verificare in gioco le altre aree panoramiche con riga iniziale negativa.
- I modi 7, 8, 9, 10 e 20 hanno verificato l'interprete AGES, la proiezione, l'apertura con tutti i filmati, la luce dell'ufficio e l'avvio da salvataggio. Log MinGW in `%TEMP%/blackdahlia-tests-bbea55f8bcac4326b363a3b11da14154` e `%TEMP%/blackdahlia-tests-69d35ba7447f4a99a8b74e8ce286faaf`.
- La stessa prova col mouse sul pacchetto precedente `e2a7d9e` lascia la grata inattiva e scade senza avviare CIN339B2. Log in `%TEMP%/blackdahlia-live-cursor-88pium63`. Compilata anche la build MSVC Release x64 da `D:/22/SCUMMVM-ALL-SRC` in un albero separato con le librerie vcpkg del profilo Black Dahlia.

## Rotazione del candelabro P36 nel museo

- C41B/N2 apriva P36 con le coordinate Y e X scambiate. Il motore ora registra le dieci maschere sul candelabro, riproduce le cinque animazioni nelle loro posizioni e allinea gli indicatori alla base. Usa il fondo originale all'apertura e disegna gli indicatori dopo ogni rotazione. I cursori originali distinguono i due versi.
- La build Windows Release x64 ha superato il rilevamento. Il modo 205 con `--candle-pins` ha confrontato il fondo con P36_BG.PCX, verificato che il clic nella vecchia posizione non ruoti il pezzo e risolto l'enigma col mouse in SDL Surface e OpenGL. Log in `%TEMP%/blackdahlia-live-cursor-hucfeqiv` e `%TEMP%/blackdahlia-live-cursor-u9gdpmjx`.
- I modi 7, 59, 58, 34 e 39 hanno confermato l'interprete, l'oggetto 131 nel museo, i dettagli di C41A, il dente della cassettiera e l'invito di C19A. Log in `%TEMP%/blackdahlia-tests-7d37c0f7b8e44f85ada6f7efff438001`.

## Audio della vasca al risveglio di Cassandra

- I due screenshot corrispondono alla vasca D04Z1B e al ritorno CIN330B1. Il comando di trasferimento avvia i filmati del risveglio prima di preparare la vista successiva. D04WATER si arresta all'ingresso di `exit_dreams` in C30A e C30B. Il campione rimane attivo nella vasca e nella visione DE3D4B.
- Le acquisizioni locali SDL Disk confrontano la build precedente `f065992` con quella corretta. In DE3D4B il contributo di D04WATER è uguale. In due intervalli di un secondo di CIN330B1, a 2 e 5 secondi, il segnale sottratto coincide con il campione dell'acqua con correlazione 1,0000 a quattro decimali. Catture, log e script di confronto rimangono in `%TEMP%/blackdahlia-dream-water-audio`.
- Build Windows Release x64, rilevamento e modi 7, 20, 60 e 61 passati. Il modo 61 verifica che la vasca conservi il suono e che entrambi i ritorni lo fermino prima dei filmati. Log in `%TEMP%/blackdahlia-tests-d9856b41549a40d1b77cbfa04910750a` e `%TEMP%/blackdahlia-tests-f8a07043e2254e8b8f532cea6b95cdc8`.

## Estrazione delle chiavi dalle serrature P40

- Il PE italiano separa la rotazione della serratura e la presa della testa della chiave. Il motore usa il rettangolo originale da 31×23 per la presa. Una chiave girata va raddrizzata prima di estrarla. Le chiavi dritte si possono riporre con un secondo clic o trascinare. Il rilascio del primo clic sulla stessa sede lascia la chiave in mano.
- Il modo interattivo 206 in SDL Surface ha verificato la chiave incompatibile, il reinserimento nella stessa sede, il blocco dell'estrazione con chiave girata, il trascinamento e l'estrazione da tutte e otto le serrature prima della soluzione. Log in `%TEMP%/blackdahlia-live-cursor-1ukoscu2`. La prova desktop OpenGL si è interrotta per lo spostamento del puntatore prima del primo clic.
- Build Windows Release x64, rilevamento e modi 7 e 65 passati in `%TEMP%/blackdahlia-tests-24810d87b40343b5aac626ba2894c61e`. I modi 34 e 39 per cassetta, dente e invito sono riusciti in `%TEMP%/blackdahlia-tests-2c48929128b34f0c949f3e0ab2cafa24` e `%TEMP%/blackdahlia-tests-7b5a8fd8a01442fb9d0270cf4a0e76f9`.

## Dimensione del fascio della torcia nei panorami

- Le maschere FLITE da 92×92 della torcia elettrica coprono 184×184 pixel. Il compositore applica la scala 2× della routine originale anche alle undici maschere TORCH.SMK di E07. Il fascio resta nel riquadro del panorama e usa la tabella di luminosità della scena.
- Il PE italiano ha dato lo stesso risultato al pixel per FLITE0, FLITE2 e FLITE5, con la maschera al centro e presso i due angoli. Il controllo si ripete con `tools/inspect-panorama-projection.py PE --flashlight-data GAME_DATA`. Il modo 201 ha verificato il compositore di ScummVM e le fasce nere su D02S2, E05S2 ed E07CS1.
- La build Windows Release x64 ha superato rilevamento, modo 7, modo 20 e avvio da salvataggio, oltre al modo 201. Log in `%TEMP%/blackdahlia-tests-05d21d87e6a04324a805941a28a3d652`. Il modo 70 ha verificato l'ingresso in E07 con torcia e bussola e il modo 71 il ripristino in E07 e l'uscita verso E11. Log in `%TEMP%/blackdahlia-tests-a74a036992b646e6a1d1d976b764a754` e `%TEMP%/blackdahlia-tests-b3e8e732c4e449af90e6b5b80db2cd48`.
- I modi 48 e 68 hanno collaudato la torcia di C23C e la sequenza dell'argano in E05 fino a N1B. Log in `%TEMP%/blackdahlia-tests-7d28ee59ba774c3dbc882ae049108338`.
- I modi 8, 9 e 10 hanno verificato proiezione, camminate, apertura completa e luce dell'ufficio. Log in `%TEMP%/blackdahlia-tests-17c56af93e6e4639b5ca0f8d2738de6d`.

## Passaggio dal tesoro di E03 a E05

- I fotogrammi delle due segnalazioni corrispondono a CIN403A.SSK e a E03_Z3.SMK nell'edizione italiana. L'evento `dahlia_treasure` a `0x11d9` in E03.AEX riproduce CIN403A e SR402A prima del trasferimento a E05. Il gestore conserva il dettaglio per la visita e lascia il filmato a schermo quando l'evento trasferisce il controllo alla scena successiva.
- Il modo 66 confronta lo schermo indicizzato dopo i filmati con il primo piano conservato. Per riprendere il collaudo dalla partita, usare il salvataggio prima della terza porta e verificare il passaggio a E05 anche con l'interruzione manuale dei filmati.
- La build Windows Release x64 ha superato il rilevamento e i modi 7, 34, 39 e 66. Il modo 66 ha riprodotto per intero entrambi i filmati, verificato che il primo piano non venga ridisegnato al termine e raggiunto E05/N2. Log in `%TEMP%/blackdahlia-tests-63da38fa98574e8d88c6181809af2192` e `%TEMP%/blackdahlia-tests-3f772fd5bace4ced8cbf6acf85cafee4`.

## Camminata verso l'argano di E05

- Lo screenshot corrisponde al panorama comune a E05S1 e E05S1B e al rettangolo della camminata verso N4. La build precedente mostrava il cursore di camminata anche con l'area disabilitata dall'INIT. Un clic dalla partita ripresa in N2, dopo essere andati subito in N1, ha riprodotto il rifiuto. Il flag 242 viene acquisito tenendo la torcia sull'argano visibile fra le casse in N3, sotto il drappo.
- I collegamenti ora rispettano lo stato AGES all'ingresso del panorama e si aggiornano dopo l'interazione. Il flag 241 appena impostato da P42 seleziona così E05W41B verso N1B durante la stessa visita a N4.
- La build Windows Release x64 ha superato il rilevamento e i modi 7, 68, 69 e 70. Il modo 68 verifica il blocco prima dell'indizio, la camminata dopo l'indizio e il ritorno da P42. I modi 69 e 70 raggiungono rispettivamente la sconfitta e la fuga in E07. Log in `%TEMP%/blackdahlia-tests-c54e6bf0b7ab4327b8ec451dc6d17133` e `%TEMP%/blackdahlia-tests-592804b353bf40929131b7a76bfccb7f`. Rimane da completare la sequenza con il mouse su desktop, usando una copia del salvataggio iniziale di E05/N2.
- I modi 8, 9, 10 e 20 e l'avvio da salvataggio sono riusciti in `%TEMP%/blackdahlia-tests-4bae301c37de45c48fcaef47dbf6a36b`.

## Camminate nella cripta E07

- I salvataggi del punto segnalato indicano E07/N1 nell'edizione italiana, con E06S1.PCX. Le camminate con `SHOW=0` rimanevano disponibili nelle viste diagnostiche, ma erano escluse dai clic durante la partita. La nuova prova riproduce il rifiuto del primo clic con il vecchio risolutore in `%TEMP%/blackdahlia-tests-e007f3e724b64aa3bddc99871efcb824`.
- Il modo 71 invia pressione e rilascio del mouse attraverso il ciclo del panorama per i cinque passaggi del percorso da N1 a N19. Il primo clic è al centro nella posizione d'ingresso. Il test continua con salvataggio, ripristino e trasferimento alla terza porta del tempio.
- La build Windows Release x64 ha superato rilevamento e modi 7, 71, 73 e 148. Il modo 73 prosegue con i cilindri fino a E13, mentre il modo 148 verifica le camminate di C35B. I log sono in `%TEMP%/blackdahlia-tests-dbd2b4d771814c61b9959b9bce1af09a`, `%TEMP%/blackdahlia-tests-919889c6f84f4cc2aef839eec1bd9b0c` e `%TEMP%/blackdahlia-tests-334c141cf9a941929df922d6bcae58a6`.
- Anche i modi 8, 9, 10 e 20 e l'avvio da salvataggio sono riusciti. Log in `%TEMP%/blackdahlia-tests-1bd7b66beab14833b04e3787dcbc446e`.

## Stanza del sarcofago E08

- Il confronto del fotogramma segnalato con E08S1, E09S1 ed E10S1 identifica E08/N1. Il runtime apre i dettagli originali dello scudo, dei vasi, delle nicchie e del contenuto della cassa. I primi piani Smacker di tipo 1 si ripetono e il panorama riprende dalla stessa inquadratura al ritorno.
- Il modo 186 copre tutti gli eventi di E08/N1, compresi i due lati dello scudo e del sarcofago, il dettaglio figlio E08Z3, il manufatto, la nota delle rune e il rientro in E07.
- La build Windows Release x64 ha superato rilevamento, modi 7, 12, 20, 34, 39 e 186 e avvio da salvataggio. I log sono in `%TEMP%/blackdahlia-tests-af075299cc394c77ab081cec884539f1`, `%TEMP%/blackdahlia-tests-6faeef11c4aa4f78b13caedc557d9723` e `%TEMP%/blackdahlia-tests-01f941e119ee4a588423e142f9160976`. La prova usa i gestori AGES per i dettagli e la giunzione. Il confronto visivo col mouse su desktop rimane da eseguire.

## Input del panorama E08 e uscita

- La build `b350ab2` apriva E08S1 ma non registrava le aree interattive in partita. Il problema interessava anche E10. Il modo 186 invocava ancora direttamente i gestori e non rilevava il difetto. Ora entrambe le stanze passano dal ciclo interattivo del panorama e il modo 186 preme e rilascia il mouse sui dettagli e sulle porte.
- La prova su desktop Windows ha ricaricato copie dei salvataggi E08 e usato il mouse. Lo scudo si è aperto e richiuso. Il clic nella porta ha riprodotto tutti i fotogrammi di CIN408B ed E07CW1I e raggiunto E07/N12. Log in `%TEMP%/blackdahlia-live-cursor-32tek08_` e `%TEMP%/blackdahlia-live-cursor-6o_j3sqw`.
- In E10 la vasca attraversa la giunzione con ascissa iniziale −1. Il riconoscimento del clic accetta il rettangolo su entrambi i lati, anche per le due aree gemelle di E05.
- Build Windows Release x64, rilevamento e modi 7 e 186 verificati. Il modo 186 ricarica E08 dal salvataggio diagnostico .076, apre i dettagli attraverso il ciclo del panorama e collauda le due uscite fino a E07. Log in `%TEMP%/blackdahlia-tests-c92029502a5746169cca768f433b4b78`.
- Anche i modi 8, 9, 10, 20, 68 e 71 e l'avvio da salvataggio sono riusciti. Log in `%TEMP%/blackdahlia-tests-339230ffdb024fc8bdb4a10e1297eb09` e `%TEMP%/blackdahlia-tests-d8d67899e59b4d32bd1b35765c726019`.

## Censimento delle interazioni nelle stanze

- I 122 AEX italiani contengono 270 panorami con 1.175 hotspot. Il confronto con le condizioni di ingresso del motore ha individuato otto panorami con aree definite da AGES che la build precedente non collegava al mouse. Erano C16 e C16B/N1–N2, E09/N1 ed E12/N1–N3. I panorami senza INIT o ACTIVE possono ora registrare gli hotspot anche senza un caso specifico per la stanza. C16 e C16B eseguono i propri INIT.
- C09B/N2 collega i due eventi della mappa a C09B/N3 (`0x377e`), la stessa proiezione piana ritagliata usata dal telefono del deposito. I quattro rettangoli di uscita riportano al panorama con la posizione richiesta da NEXTNODE.
- In E09 gli eventi `0x074e` e `0x0778` usano il dettaglio della serratura e l'evento `0x08ee` torna a E07. Il fotogramma di raccordo dei quattro primi piani Smacker è presente nei file originali. Anche gli ulteriori dettagli fissi di E10 passano dal gestore dei dettagli.
- In E12 il runtime esegue le scelte originali delle scene fisse P0–P6, nei due sensi, e usa le sequenze di sconfitta `loose_up` (`0x1c2b`) e `loose_down` (`0x1c86`). I primi piani della cassa di Landolf usano i dialoghi e le uscite originali. E09 ed E12 ripristinano l'audio della torcia al rientro in E07.
- Il censimento usa `tools/census-ages.py --panorama-input` e `--static-cursors`. I risultati descrivono le aree presenti negli script. La verifica del singolo esito richiede una prova nel motore.
- Compilazione MSVC Release x64 e rilevamento riusciti. Passano i modi 7, 8, 9, 10, 20, 23, 34 e 186, incluso l'avvio da salvataggio del modo 20. Il modo 207 usa clic sintetici nel ciclo di input del motore. Per E12PA0 il confronto delle aree AGES con il primo piano conferma che l'origine verticale del rettangolo è la fascia di gioco a y=90.
- Il modo 207 passa. Verifica C09B/N2–N3, le camminate di entrambe le versioni di C16, tutti gli eventi di E09/N1, la cassa, lo scudo e gli altri primi piani di E12/N3, la scala percorsa nei due sensi, il ramo di sconfitta in salita e il ritorno a E07. Log in `%TEMP%/blackdahlia-tests-09fbb6c08cb648ac9765c2a763650613`. I modi 7 e 20 sono stati ripetuti sulla stessa build in `%TEMP%/blackdahlia-tests-5cfa1560dd8e490fbac3f5ddc60c776d`.

## Filmati nascosti originali

- Il censimento dei 122 AEX italiani individua quattro clic la cui prima condizione legge l'operando 250. In C33A/N2 `0x1907` apre la mappa con il clic ordinario e riproduce MS333EE con Maiusc. In E05/N3 `0x0e7c` corrisponde alla rastrelliera e riproduce JP405EE con Maiusc. In T02/N2 `0x1c43` riproduce CIN5T2EE con Maiusc sul controllore. L01/phone_code `0x14d6` riproduce JP5L1EE1 oppure JP5L1EE2 quando si fa clic su Jim durante la scelta telefonica.
- Il PE italiano `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43` acquisisce Maiusc con GetKeyState (VK_SHIFT, 0x10) a `0x4418fd`. Il motore usa il modificatore al clic e mantiene indipendente il valore salvabile del flag 250. In L17/N2 `0x227f`, il comando P73 scrive 250 come esito dell'oculare prima di controllarlo. Quella condizione continua a leggere il flag di gioco.
- Il dispatcher del comando 61 a `0x4079f1` installa il gestore ABC `0x430d64`. Il nativo confronta il contatore con 15 a `0x430dba` e lo azzera a `0x430dd2`. Rimane il gestore già presente che riproduce JP5L3EE attraverso L03/`wrong_file`. Le tre coordinate alternative del telescopio e i cinque filmati corrispondenti sono già collegati a P73.
- Il modo 208 ha completato MS333EE, JP405EE, CIN5T2EE, JP5L1EE1 e JP5L1EE2 con gli eventi di gioco. Verifica anche che il flag 250 già impostato non avvii i filmati senza Maiusc nelle tre viste panoramiche. Log in `%TEMP%/blackdahlia-tests-dc4bc17b81f24d2ead1ef7ed2ebba680`.
- Nella posizione P73 `(-10, -25)`, `0x433c96` legge il modificatore e `0x433c9b` sceglie fra TE3617A e TE3617EE. `0x441652` restituisce i due bit bassi per Maiusc. Il motore seleziona ora TE3617EE con Maiusc al rilascio del mouse. La posizione `(-8, -45)` conserva il sorteggio fra TE2617A e TE2617A2 e la posizione `(2, 5)` usa TE1617A.
- La guida contemporanea descrive i clic della casa dei Santini, della cantina e del telefono. L'intervista a Darren Eliker conferma anche la rotazione e l'archivio ABC. [Guida di Mystery Manor](https://mysterymanor.net/EasterEggs/eastereggsBlackDahlia.htm) e [intervista a Darren Eliker](https://www.justadventure.com/2001/07/21/interview-with-darren-eliker/).
- Gli eventi L05/N1 `0x07ab` e `0x07db` contengono le battute GC5L5EE e GW5L5EE per Gracie e Gabe. Le risorse WAV sono installate e gli eventi usano il percorso già presente per la voce del panorama. Resta il confronto in gioco col mouse.
- La build di regressione ha passato rilevamento, apertura originale, salvataggi e modi 7, 8, 9, 10, 20, 81, 89, 94, 109, 110, 144 e 179. Il modo 94 ha riprodotto tutti i 213 fotogrammi di JP5L3EE, poi ha permesso di trovare il documento corretto. Il modo 179 ha completato JPSPINEE dopo il rilascio del mouse.
- Nella build finale passano i modi 7, 20, 109 e 208. Il modo 208 include i sette filmati completi, con TE3617A e TE3617EE distinti dal selettore usato dall'oculare. Log in `%TEMP%/blackdahlia-tests-09c8086c34f94d0194ead97efb5152a9` e `%TEMP%/blackdahlia-tests-f85dcd964d3d4821a6f204ecc6c7e713`.
- Anche il modo 110 è passato sulla build finale. La soluzione ordinaria di P73 ha riprodotto i filmati originali e raggiunto L20/N1 attraverso CD6B. Log in `%TEMP%/blackdahlia-tests-96a23b20bce04c1bbf71ac503465cea8`.

## Filmato dopo i cilindri P44

- La schermata segnalata coincide con E11/N2 (`E11S2.SMK`, blocco `0x10fd`). Nel salvataggio immediatamente precedente l'ultimo cilindro era ancora al fotogramma 6. Nell'autosalvataggio successivo risulta al fotogramma 9, con flag 243 e scena `cin411b` attivi e ingresso in E13/N1. Il percorso e le risorse sono stati controllati sull'edizione italiana.
- In `E11.AEX` il comando 44 della faccia finale sospende l'evento `0x1310`. La ripresa chiama `solve_p44` a `0x1092`. La condizione sul flag 243 è a `0x10bb`, CIN411B a `0x10c5` e il trasferimento a E13 a `0x10e0`. L'installazione italiana risolve CIN411B.TSH in `P4B/CIN411B.SSK` (181 fotogrammi).
- Il trascinamento termina appena l'ultimo cilindro raggiunge il fotogramma corretto. CIN411B richiede un nuovo clic per essere saltato con il mouse. Il rilascio del trascinamento resta associato al puzzle. Esc e Spazio continuano a saltare il filmato. Il modo 209 accoda gli stessi tre movimenti e il rilascio, quindi controlla l'esito AGES e l'ingresso in E13. Lo script di collaudo richiede la riproduzione completa nei modi 73 e 209.
- Compilazione MSVC Release x64 e rilevamento riusciti. I modi 73 e 209 hanno riprodotto tutti i 181 fotogrammi e raggiunto E13. Il modo 209 ha superato anche la prova con la resa video originale. Sono passati i modi 7, 8, 10, 20, 72 e 179, incluso l'avvio da salvataggio. Log mirati in `%TEMP%/blackdahlia-tests-1d909d0d1f304268a75bdf5f69839c24`, `%TEMP%/blackdahlia-tests-3657b02370f443ac80331ed3f48c0145` e `%TEMP%/blackdahlia-tests-094d607b82aa4693924e1e84fde98d7e`.
- Anche l'apertura completa è passata nel modo 9. Log in `%TEMP%/blackdahlia-tests-85fb1efe71354cdc804f4f2034c3df9c`.

## Passaggio dal pugnale alla chiesa E14

- Nell'edizione italiana il fotogramma segnalato coincide con l'ultimo dei 535 di `P4C/CIN413C.SSK`. Immagine e voce del filmato terminano a circa 35,66 secondi. `E13.AEX` riproduce il filmato a `0x220e` e trasferisce il gioco a E14 a `0x223f`. `E14.AEX` chiama `CIN414A.TSH` a `0x205b` e raggiunge N1 a `0x2076`.
- `P4C/CIN414A.TSH` contiene 968 fotogrammi e il primo è programmato a 11.600 ms dall'inizio della traccia audio. Il lettore IAVF cancellava la superficie di gioco in memoria e l'aggiornava a schermo solo alla prima immagine del nuovo filmato. Ora mostra il nero durante l'introduzione di sola voce e presenta il primo fotogramma al tempo registrato. La composizione dei filmati nell'inventario usa la superficie dedicata.
- Il modo 74 richiede a collaudo la sequenza completa di 535 fotogrammi, la pubblicazione del nero prima del primo fotogramma di CIN414A, tutti i 968 fotogrammi e l'arrivo in E14/N1.
- Compilazione MSVC Release x64 e rilevamento riusciti. Il modo 74 passa in OpenGL sia con la resa predefinita sia con `-OriginalVideo`. Il controllo rifiuta il log della build precedente. Passano anche i modi 6, 7, 20, 61, 178, 179 e 209, incluso l'avvio da salvataggio. Log del modo 74 in `%TEMP%/blackdahlia-tests-8ac04ba6c355494e80c23d5e875dbeb5` e `%TEMP%/blackdahlia-tests-bf380e19d7b84a71bfa6473e8d7a786f`.

## Spago e valigia nel vagone bagagli

- La schermata corrisponde a T03/N2 (`P5A/T03S2.PCX`, blocco `0x19e0`). Nell'edizione italiana il clic `0x1ce3` chiama JP5T3A e programma il dettaglio `0x1f70` con il comando `0x1d46`. Il dettaglio attende 10 secondi e controlla il flag 198. Il segnale della valigia usa lo spago (flag 138), attiva 198 e chiama JP5T3B tramite `0x1d6b`. Il filmato finale dello spago ha 237 fotogrammi.
- All'uscita dall'inventario il timer veniva verificato con i millisecondi del sistema, mentre l'avvio, il salvataggio e il ciclo del panorama usavano il tempo di gioco. Con un salvataggio ricaricato, la sottrazione poteva far scadere immediatamente il tentativo. L'inventario ora usa la stessa base temporale del panorama.
- I modi 82 e 83 simulano una partita ripresa con un tempo di gioco già accumulato, premono Usa nell'inventario e richiedono JP5T3B completo. Il modo 82 verifica anche il ripristino del timer e l'uscita verso T02/N3. Il modo 83 verifica la caduta, il nuovo tentativo e la sconfitta a tempo.
- Con il codice precedente, il nuovo test 82 ha riprodotto SC5T3A e il suono di rifiuto dopo Usa. La build corretta compila in MSVC Release x64, rileva il gioco e passa i modi 7, 20, 81, 82 e 83. I log della regressione sono in `%TEMP%/blackdahlia-tests-572f583d97e14ca19522ccf554703be6`.

## Mouse e movimenti alternativi della cassa P59

- Il clic del vagone bagagli in `T03.AEX/N3` a `0x22d3` apre il dettaglio con il comando 59. La soluzione passa dal flag 247 a JP5T3E e disattiva l'area della cassa. Il puntatore usa la stessa area valutata dal clic. Il primo intervento abbinava la pressione e il rilascio sulla stessa area, regola poi corretta dopo il confronto con il dispatcher nativo.
- Sul PE italiano `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43` il dispatcher `0x42e54d` ricava l'azione dall'area, il ciclo interno `0x42f499` distingue le due uscite e il cambio di vista, e le aree assegnano i cursori 9 e 11. Le prove con `tools/trace-p59.py --draws --hitboxes` confermano che un secondo pezzo non sostituisce quello selezionato. Lo stesso confronto individua gli sprite 46 e 63 per il foro inferiore destro del perno lungo, gli sprite alternativi dei fermi e le maschere del cursore dopo il ritorno della slitta e del fermo inferiore.
- La build finale MSVC Release x64 rileva il gioco e passa i modi 7, 20 e 92. La prova Windows con SDL Surface ha verificato il puntatore, i clic annullati, le due viste interne e tutti i 19 clic del percorso. Entrambe le prove di P59 hanno riprodotto tutti i 427 fotogrammi di JP5T3E. Log in `%TEMP%/blackdahlia-tests-20c85c20eccc4b2abe883627d4b78cc1` e `%TEMP%/blackdahlia-live-cursor-dixqme_m`.

## Pressione e rilascio nel baule P59

- Il fotogramma segnalato corrisponde a `P59_BG.PCX` nel pacchetto del vagone bagagli. Il PE italiano imposta `0x2001` per i venti hotspot con maschera a `0x42de87` e `0x42e036`. I cinque rettangoli di uscita e ispezione ricevono il valore `2` a partire da `0x42e147`. L'esecuzione isolata di `0x44f878` restituisce l'azione alla pressione per `0x2001` e al rilascio per `2`. La prova ha sostituito soltanto le chiamate grafiche del gestore.
- I pezzi ora si muovono alla pressione del tasto sinistro. I controlli delle viste reagiscono al rilascio dentro i rettangoli originali. Il rilascio con cui si apre il coperchio resta associato al coperchio. La stessa regola vale per l'ultimo movimento, affinché il rilascio non salti JP5T3E.
- Il nuovo collaudo Windows confronta l'immagine prima e durante la pressione, verifica il rilascio sopra un altro perno e controlla che l'ispezione cambi solo al rilascio. Il nuovo test riproduce il difetto sulla build precedente.
- Con la build MSVC Release x64 corretta passano riconoscimento, modi 7, 20, 92 e 209 e la prova reale con il mouse in SDL Surface. Il rilascio finale ha lasciato riprodurre tutti i 427 fotogrammi di JP5T3E. Log in `%TEMP%/blackdahlia-tests-0bd9f54b57a84119bd33a49e8b8b23a5` e `%TEMP%/blackdahlia-live-cursor-egzpkqn3`. La prova negativa della build precedente è in `%TEMP%/blackdahlia-live-cursor-1ruetsrh`.

## Perno corto nel foro frontale di P59

- Il tracciamento del PE italiano con `tools/trace-p59.py BD_WIN._XE --hitboxes --draws 0 11 0` mostra I50 all'inserimento e I12 all'estrazione. Il ramo del foro a `0x430436` seleziona I40 se la piastra è già montata sul davanti. Il ramo di estrazione a `0x42f893` usa I13 con la piastra montata. ScummVM usava sempre l'ampia immagine I61 all'inserimento del perno corto e poteva mostrare una maniglia davanti.
- Il modo 92 verifica inserimento ed estrazione con e senza piastra frontale. La prova Windows controlla che il movimento del perno modifichi solo il rettangolo 14×12 dell'immagine originale prima di proseguire con la soluzione.
- La build MSVC Release x64 rileva il gioco, passa i modi 7, 20 e 92 e riproduce i 427 fotogrammi di JP5T3E. La cattura SDL Surface respinge il disegno della build precedente e conferma il rettangolo corretto all'inserimento. Gli spostamenti del puntatore durante le prove sul desktop hanno impedito di completare anche da lì il percorso. Log automatici in `%TEMP%/blackdahlia-tests-284e3714c0914d8c9f922c16005ecfed` e prova negativa in `%TEMP%/blackdahlia-live-cursor-0mez202a`.

## Proseguimento di P59 dopo il perno frontale

- Il tracciamento del PE italiano conferma che la sequenza `0 11 5 19` parcheggia il perno corto nel foro frontale, abbassa il fermo superiore e apre il coperchio. Dopo `0 7 5 0 9`, il perno rientra nella sede del fermo e l'area del fermo si disattiva. Il perno si può riprendere per proseguire. Nel ramo di apertura del fermo con il perno già nel foro frontale il PE ridisegna il foro superiore vuoto con I0.
- Il foro frontale accetta la maniglia quando la piastra è montata. Il confronto con il PE prima e dopo la piastra, partendo dalla sequenza `0 7 1 8 5 19 5 6 1 14 4 0 13 2 7 2`, mostra quando l'area del foro 11 entra nell'elenco delle aree disponibili. Il modo 92 verifica i due fermi, l'apertura del coperchio dopo il foro frontale e il vincolo sulla maniglia.
- Il modo 210 carica lo slot 53 di T03/N2 dopo la lettura del registro dei bagagli. Esegue la camminata verso T03/N3 e apre P59 per la prova col mouse. `--winslow-crate-save` copia il salvataggio in una cartella temporanea. La prova abbassa il fermo superiore e apre il coperchio subito dopo aver collocato il perno corto nel foro frontale, quindi completa il percorso con i clic.
- Compilazione MSVC Release x64, riconoscimento e modi 7, 20, 92 e 211 riusciti. Il modo 211 ha ripreso una copia del salvataggio effettivo di T03/N2, ha eseguito tutti i 19 passaggi con il perno nel foro frontale e ha riprodotto i 427 fotogrammi di JP5T3E. Log in `%TEMP%/blackdahlia-tests-5a7b0ac173844069a72bd98d0c83d533` e `%TEMP%/blackdahlia-tests-899b705bbce14253b2f333215c4e077e`. La prova Windows con il percorso precedente completo si è conclusa sulla build precedente. Gli spostamenti del puntatore sul desktop hanno interrotto le prove interattive dalla copia del salvataggio.

## Piastra e maniglia nel foro frontale

- Nel PE italiano, dopo `0 11 5 19 1 8 5 6 1 14 4 2 7 3`, il perno corto occupa il foro frontale 11 e la piastra in mano può tornare alla sede 17. L'area 18 per montarla di fronte resta disattivata finché il perno occupa il foro. Rimessa la piastra a sinistra, il nativo sposta la maschera HS3 in (61,183). Il percorso `17 0 13 3 18 2 11` libera il foro, monta la piastra e inserisce la maniglia.
- Con la piastra montata e il perno reinserito nel foro 11, il PE mantiene attivi solo i pezzi 0 e 2. ScummVM ora disattiva la maschera della piastra in quello stato, così il perno resta recuperabile col mouse. I modi 92 e 211 verificano i due tentativi che prima potevano bloccare il puzzle, poi completano la soluzione in 25 passaggi.
- Build MSVC Release x64 e modi 7, 20, 92 e 211 riusciti. Il modo 211 riparte da una copia del salvataggio T03/N2. La prova Windows con il mouse conferma il rifiuto della piastra, il recupero del perno e il montaggio della maniglia fino ai 427 fotogrammi di JP5T3E. Log in `%TEMP%/blackdahlia-tests-836ead88def54ce2bd78cc058404eeb9`, `%TEMP%/blackdahlia-tests-a83bdd15473b4182b4cd201b01eea79e` e `%TEMP%/blackdahlia-live-cursor-0q61lor7`.

## Soluzione col mouse e filmato del sarcofago P46

- Nell'edizione italiana, P46_INI.INI definisce 27 blocchi sulla griglia 10 × 6 e indica le celle 0, 9, 50 e 59 come angoli da liberare. Una sequenza di 61 mosse ottenuta dalla griglia è ripetibile con `--slider-solution` dal dettaglio di E09 del modo 195.
- Sulla build 5122c42 il rilascio dopo l'ultimo movimento interrompeva JP409A al fotogramma 1. Il gestore dei dettagli ora richiede un nuovo clic durante JP409A per saltarlo, come per i filmati già protetti dopo P44 e P59.
- Il collaudo Windows in SDL Surface ha verificato che un blocco non entri in una cella occupata, quindi ha liberato tutti e quattro gli angoli con il mouse. JP409A è stato riprodotto per tutti i 110 fotogrammi e il dettaglio E09MID1 per tutti i 75. Anche `--slider-code` ha raggiunto lo stesso risultato. Log in `%TEMP%/blackdahlia-live-cursor-1g6tl_df` e `%TEMP%/blackdahlia-live-cursor-avnhteq5`. Difetto riprodotto in `%TEMP%/blackdahlia-live-cursor-tykxzzqp`.
- Riprendere dal confronto degli effetti e delle animazioni di P46 con il gioco italiano e dalla verifica delle diramazioni ancora aperte in TODO.md. In L02 il modo 91 copre l'espresso. Il ramo standard parte da 0x235c e attiva SC5L2IB2. WMAP11 applica i flag 361, 362, 363, 364 e 365 nel ramo standard da 0x04dd. L'espresso salta 363 e 364. Restano da verificare i cinque passaggi del ramo standard e la consegna della ricevuta.
- Build MSVC Release x64, rilevamento, avvio da salvataggio e modi 7, 12, 20, 34, 39 e 194 riusciti. Log in `%TEMP%/blackdahlia-tests-e5a418b3668049e0b052129c3ed1081a`.

## Spedizione standard a Los Angeles

- Il modo 212 apre L02 dalla mappa di Los Angeles e usa il pacco 141. Seleziona il servizio standard nel ramo 0x2330, riproduce SC5L2IB2 e riceve l'oggetto 139. La prima presentazione anticipata riproduce RC5L2IC1 e lascia la ricevuta utilizzabile.
- Il test controlla gli avanzamenti 361, 362, 363 e 364 di WMAP11 prima della consegna 365. Il ramo espresso, esercitato dal modo 91, verifica 361, 362 e 365 e il rifiuto anticipato RC5L2PB.
- La build MSVC Release x64 rileva il gioco, avvia da salvataggio e passa i modi 7, 20 e 212. Il modo 212 ha riprodotto i 1299 fotogrammi di RC5L2IC1, i 422 di RC5L2IC2 e i filmati di ritorno. Il modo 91 ha confermato il percorso espresso. Log in `%TEMP%/blackdahlia-tests-4baa4b87db9146e48d2e63fcdd758ba8` e `%TEMP%/blackdahlia-tests-6136eca8aa334528b436fc0373fde862`.
- Riprendere dal confronto dei quattro campioni WAV e dell'animazione di P46, a partire dagli indirizzi registrati in docs/ages-expressions.md. Per verificare la spedizione standard da una partita normale, usare una copia del checkpoint .053 a Los Angeles e percorrere la ricezione in L02.

## Movimento e suoni originali del sarcofago P46

- Il PE italiano riconosce il movimento oltre cinque pixel, anima una cella in passi di cinque pixel con intervalli decrescenti e riallinea il puntatore. ScummVM ora disegna i fotogrammi intermedi, riproduce P46_MOVE e P46_HIT durante ogni scivolata e usa P46UNLOK e P46LOCK quando cambia l'occupazione di un angolo.
- La prova Windows con SDL Surface ha respinto una collisione, catturato un fotogramma intermedio e verificato il riallineamento del puntatore dopo un trascinamento breve. Ha eseguito 63 spostamenti con entrambi i suoni degli angoli e misurato un segnale PCM durante il primo trascinamento con musica e voci a zero. JP409A ha riprodotto tutti i 110 fotogrammi e il dettaglio E09MID1 tutti i 75. Il codice blockhead ha riprodotto lo stesso seguito. Log in `%TEMP%/blackdahlia-live-cursor-0t6lba58` e `%TEMP%/blackdahlia-live-cursor-0vekppcz`.
- Compilazione MSVC Release x64, rilevamento, avvio da salvataggio e modi 7, 20 e 194 riusciti. Log in `%TEMP%/blackdahlia-tests-483b00b994c3472b90e6f33f66ba7787`.
- Restano il confronto a schermo col gioco italiano e il ruolo delle quattro risorse P46_H. Indirizzi e campioni sono in docs/ages-expressions.md. La spedizione standard resta da ripetere da una copia del checkpoint .053 nella partita normale.

## Sconfitta diretta dal panorama C10B/N1

- Nell'edizione italiana l'hotspot di N1 a 0x0adc ricentra il panorama, esegue C10W14, ferma C10MUS, riproduce JP110E5 e trasferisce al blocco loose a 0x1045. L'INIT di loose rimuove il mirino 24 e chiude la partita.
- Il modo 213 proietta l'area originale del panorama e invia gli eventi del mouse. Verifica che il ramo termini senza trasferimento e che non venga impostato il flag 121. Il test richiede tutti i 35 fotogrammi di C10W14 e i 345 di JP110E5. Resta la prova del ritorno al menu e del recupero del salvataggio durante la partita continua.
- Compilazione MSVC Release x64, rilevamento, avvio da salvataggio, modi 7, 20 e 213 riusciti. Log in `%TEMP%/blackdahlia-tests-ac74e89c74914b28b85b6ca179219a17` e `%TEMP%/blackdahlia-tests-74ee58c041ed4c42bceb67e3c0a310a4`.

## Audit degli enigmi dell'edizione italiana

- La [matrice del collaudo](docs/puzzle-audit.md) copre i 35 identificatori delle directory PUZZLE e le interazioni di storia senza pacchetto dedicato. Il comando `tools/census-ages.py --commands` elenca 242 chiamate nei 122 script, con 48 identificatori distinti.
- La lacuna confermata è P78. C33A apre il dettaglio a 0x17d0 e invoca il minigioco a 0x1d8a. Il PE italiano instrada da 0x407a65 a 0x435490. Il porting non ha il gestore 78. P20 contiene nove BBM e va ancora ricondotto a un chiamante.
- La build Windows separata ha superato rilevamento, avvio da salvataggio e 21 modi rieseguiti. La matrice collega i log e indica per ogni caso la prova documentata, con le lacune di input e fedeltà ancora aperte.

## Identificazione di P20 in C22C

- P20 è il pacchetto grafico dell'apparecchio di ascolto. Cinque BBM corrispondono alle sovrapposizioni sciolte C22Z1A–E. Il percorso distribuito usa il segnale d'inventario di C22C/C22N3, P20_PLT1.WAV e il ramo degli occhiali. Il comando 20 è assente anche dalla tabella del dispatcher nel PE italiano.
- I modi 7 e 48 hanno superato rilevamento, raccolta del disco, uso nell'apparecchio e passaggio a C23C con il filmato originale. Log in `%TEMP%/blackdahlia-tests-eb457157da2d48db87fa7463aee705da`. La matrice degli enigmi e le note AGES documentano la corrispondenza delle risorse e gli indirizzi.

## P78 nella scrivania di Santini

- C33A apre il dettaglio della scrivania e il comando AGES 78 carica il solitario da `P3A/PUZZLE/P78/PUZZLE.PL`. I pioli si spostano tra fori liberi e mucchio. La disposizione riparte da quella originale alla riapertura. Il rientro ridisegna `c33z3.pcx`.
- Compilazione MSVC in un albero ScummVM separato. Il modo 215 verifica l'apertura dal gestore del panorama, le maschere, il rifiuto dei fori occupati, il mucchio pieno e il ripristino del dettaglio. Il test desktop di modo 216 ha verificato trascinamento e clic, entrambi i suoni sul mixer, il ritorno alla scrivania e il ripristino della disposizione iniziale. Log desktop in `%TEMP%/blackdahlia-live-cursor-2oqf8b_s/cursor.log`.
- Rilevamento e modi 7, 34, 39, 144 e 215 superati. Log in `%TEMP%/blackdahlia-tests-7ff7b8688a914f8d98d4440f22738ff1`.
- Sulla build del checkpoint pubblicato sono stati ripetuti rilevamento, modi 7 e 215 e test desktop con i due suoni. Log in `%TEMP%/blackdahlia-tests-e971dda88f3c417a9cd2bf7bef66357b` e `%TEMP%/blackdahlia-live-cursor-sd5fkzla`.
- Per riprendere, prova il percorso da un salvataggio prima di C33A e confronta puntatore e audio con l'originale in esecuzione. Le semantiche della routine italiana e le risorse sono documentate nelle note AGES.

## P59, pezzi in mano e maniglia nel foro frontale

- Il baule usa gli sprite originali SN, LN, HA e P mentre il pezzo segue il puntatore. `P59_TEM2.MCG` sceglie l'orientamento. La composizione riparte dalla vista corrente a ogni movimento del mouse e usa i punti di presa della tabella del PE italiano.
- I pezzi si prendono alla pressione e si possono posare con un secondo clic o trascinando fino a una sede valida. Le due viste interne rispondono al rilascio. Il perno lungo nel foro inferiore destro e la maniglia in alto usano i ritocchi diversi ricavati dal PE per ciascuna posizione dei fermi.
- Rilevamento e modi 7, 92 e 211 riusciti sulla build MSVC Release x64 del checkpoint. Il test desktop da T03/N2 verifica entrambe le immagini del perno in mano, le due viste interne, il blocco della piastra e l'inserimento della maniglia per trascinamento. Il filmato JP5T3E arriva a tutti i 427 fotogrammi. Log in `%TEMP%/blackdahlia-tests-ef191bab418c40e188228a9ef9bad6cc` e `%TEMP%/blackdahlia-live-cursor-esdtyk0p`. La build precedente fallisce il controllo del perno verticale nel log `%TEMP%/blackdahlia-live-cursor-tawpi5uy`.
- Anche il test desktop dal modo 173 ha completato il trascinamento e JP5T3E. Log in `%TEMP%/blackdahlia-live-cursor-pqh2mntm`.
- Per riprendere, confrontare con l'eseguibile italiano in esecuzione le combinazioni dei pezzi fuori dai percorsi verificati. Le note AGES registrano gli indirizzi e le sequenze del tracciamento.

## Ordine dei filmati al telefono dell'albergo L01

- Il dettaglio `phone_code` riproduce prima `JP5L1A` dall'INIT a `0x138f`, mentre Jim si avvicina. Poi mostra `L01S2`, con Jim in attesa. Il modo 89 controlla la sequenza fino a quando Jim riaggancia, sia per la Polizia sia per ABC Trasporti.
- La regressione respinge l'ordine della build precedente nel log `%TEMP%/blackdahlia-tests-881c49735f7c43a88cb612e656f7fa20/mode-89.log`. I log della build Windows corretta sono in `%TEMP%/blackdahlia-tests-728034bf19e14b529814a22ecc14ecc6`.
