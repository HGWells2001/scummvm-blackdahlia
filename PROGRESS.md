# Stato del motore Black Dahlia

Il motore è un'anteprima tecnica. La progressione completa, il finale e i salvataggi restano da verificare e implementare.

## Funzionalità disponibili

- Rilevamento dell'edizione Windows esaminata dalla cartella dei dati con le sottocartelle `BDAHLIA` e `P1A`.
- Introduzione IAVF con audio PCM, menu di anteprima, panorami Smacker e PCX e puntatori BBM. I selettori di anteprima consentono di esplorare anche dettagli e filmati.
- Lettura delle tabelle, degli eventi e delle istruzioni AGES. Lo script globale assegna i due flag di avvio. L'anteprima risolve trasferimenti locali ed esterni e alcune condizioni su flag numerici.
- I clic sulle aree di navigazione risolte funzionano anche senza premere **H**. I passaggi dedotti da gestori incompleti rimangono accessibili nella vista diagnostica e nel selettore **N**.
- Una transizione cerca il filmato e il panorama di destinazione sul disco corrente e poi sugli altri dischi, accettando un solo risultato. Per i filmati TSH riconosce anche l'alias SSK. Una transizione con un filmato richiesto indisponibile o ambiguo viene esclusa. Se la riproduzione fallisce, il motore resta nel panorama di partenza. Al ritorno da un dialogo la pressione del mouse viene azzerata.

## Lacune note

- L'anteprima può ricavare una destinazione dalla fine di un gestore senza eseguirne le istruzioni precedenti. Le impostazioni di ingresso e orientamento non sono ancora applicate. Il rendering cilindrico e i puntatori richiedono un confronto con l'originale durante una partita.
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
- Il test `--boot-param=7` esegue l'ingresso di `C01A` a partire da una nuova partita e nelle due varianti di ritorno. La nuova partita con flag nominali vuoti produce `bdintro.tsh`, l'impostazione della musica, il gruppo sottotitoli 5, `bs101a.tsh` e il trasferimento in `C02A`. Il test verifica anche la risoluzione dei due filmati sui dischi. Con `bs101a` già impostato, il percorso entra invece in `N1`.
- Build Windows Release x64, rilevamento e test `--boot-param=7` e `8` superati con i dati originali. La verifica dell'ingresso copre l'ordine delle azioni, i flag e le destinazioni. La presentazione della sequenza di nuova partita resta da collaudare.
- Il menu di anteprima conserva la destinazione precedente. Per collegare la nuova partita seguire il punto di ripresa in [Percorsi di ingresso](docs/ages-expressions.md#percorsi-di-ingresso). Il prossimo blocco di lavoro è eseguire le azioni in ordine e proseguire in `C02A/start/INIT`, compresi palette e schermo, campioni WAV, `NEXTNODE` e ingresso in `C02N1`. Lo stato delle scelte di `C01A/N1/INIT` serve al percorso di ritorno.
