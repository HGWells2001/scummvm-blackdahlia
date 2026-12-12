# Condizioni AGES 2.50

L'analisi statica riguarda `BDAHLIA/BD_WIN._XE` (x86, base PE `0x400000`, SHA-256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`). Gli indirizzi dell'eseguibile sono virtuali. Quelli dei file AEX sono offset su disco.

| Evidenza | Osservazione |
| --- | --- |
| Tabella di dispatch a `0x496624`, voce `0x0d` e `0x0e` a `0x418c90` | Entrambi valutano un operando e scelgono fra due destinazioni. Nel formato su disco, l'operando inizia a +3 e comprende un byte di modalità e una parola little-endian. |
| Lettore di operandi a `0x41ab9f` | La modalità 0 legge un record tramite offset, la 1 consulta un bit numerico e la 2 risolve un nome nella lista scene. La ricerca per nome a `0x416736` consulta il bit con l'indice trovato e restituisce zero su nome sconosciuto. |
| Dispatch `0x33` a `0x41a872` e `0x34` a `0x41a93b` | Il record binario contiene due operandi con un byte fra loro. I valori 0 e 1 del byte indicano AND e OR. Il record unario nega il suo operando. Il codice originale valuta entrambi i figli dell'operatore binario. |
| Dispatch `0x35` a `0x41a97f`, `0x36` a `0x41aa1d`, `0x37` a `0x41aa8b` | Identificano disponibilità di scelte, script precedente e risposte. I primi due sono supportati nei contesti verificati; le risposte richiedono ulteriore stato di gioco. |
| Dispatch `0x1e` a `0x41a03a` | Esegue il record chiamato per offset e ripristina il contesto della chiamata. All'avvio di `C01A` le chiamate da `0x8f4`, `0x92c` e `0x99d` puntano a tre blocchi esterni di tipo 5. |

Ghidra tramite REA ha individuato il debug delle espressioni (evidenza `ev_4489f0655a1921b185e9a6bb2656bb6894c13a1263ffce3f21a35e2e634b4e17`) e l'ordine della valutazione booleana (evidenza `ev_59566284cd57b91ac9a8cc54f6085e672cc419ecff60381871bda348a33eb665`). Gli indirizzi del dispatch e le operazioni sui record sono stati confrontati con le istruzioni PE tramite Capstone.

In `C01A.AEX`, `start/INIT` usa un NOT su un flag della lista scene a `0x8e4` e un NOT sullo script precedente a `0x963`. L'evento `N1/INIT` a `0x9e4` nega una condizione sullo stato delle scelte. La voce di dialogo a `0xa45` contiene un OR di due NOT, uno dei quali contiene un ulteriore OR. `--boot-param=7` verifica le negazioni, tutte le combinazioni della condizione annidata e il rifiuto di valutare lo stato delle scelte senza un runtime di dialogo.

I blocchi esterni a `0x0eca`, `0x0ed9` e `0x0f51` hanno a +5 un riferimento alla tabella delle risorse, rispettivamente `bdintro.tsh`, `bs101a.tsh` e `w101a.tsh`. In `P1A` sono presenti `BDINTRO.TSH` e gli alias `BS101A.SSK` e `W101A.SSK`. Il dispatch 5 a `0x41881f` invoca il lettore multimediale a `0x401abc`, elabora l'esito a `0x416d4c` e imposta a 1 il bit del nome del blocco tramite `0x41677b`. Resta da distinguere gli esiti della riproduzione e le opzioni dei blocchi esterni. Il ramo a `0x90e` rilegge il flag appena dopo la chiamata iniziale, quindi il momento dell'aggiornamento va preservato.

Per ripetere la lettura dei record sul proprio disco, eseguire `python tools/disassemble-ages.py <C01A.AEX> 0x8e4 0x9c6`. Lo strumento rispetta la tabella degli operandi del file e richiede un intervallo delimitato da record.

## Percorsi di ingresso

- Con i flag nominali vuoti, la condizione a `0x8e4` in `C01A.AEX` chiama il blocco `bdintro`. Il flag controllato a `0x90e` è `bs101a`, quindi l'esecuzione lo trova ancora spento, imposta il valore 5 per `SUBTITLE`, chiama `bs101a` e accende i flag numerici 101 e 107. Il trasferimento a `0x94d` indica `C02A.AEX` con nome di ingresso vuoto. L'assegnazione della musica precede il secondo controllo.
- Con `bs101a` acceso, il percorso attraverso `0x95c` porta a `N1`. Arrivando da `C02A`, salta `cin101a.tsh`. Entrambe le varianti impostano il valore 3 per `SUBTITLE`, chiamano `w101a.tsh` e passano i valori 156 e 1300 a `NEXTNODE` prima del trasferimento.
- In `C02A.AEX`, il gestore `start/INIT` verifica `cin100a2` a `0x1379`. Con il flag spento, chiama i blocchi `cin100a1` e `cin100a2` a `0x1397` e `0x139c`. Sono presenti in `P1A` come alias SSK. Seguono gli opcode `0x22` e `0x2d`, un altro gruppo di condizioni, i campioni `c02swch.wav` e `paper.wav` tramite opcode `0x24`, `NEXTNODE` e il trasferimento a `C02N1`. Il ramo condizionale a `0x1426` può invece portare al blocco `desk_note` di tipo 0.
- Nel PE, `0x22` a `0x41a162` aggiorna la palette attraverso le routine a `0x44a390` e `0x44a3f0`. `0x2d` a `0x41a67f` disegna tramite `0x459300`, usando l'intero schermo quando la larghezza o l'altezza del record è zero. `0x24` a `0x41a3c2` passa il nome del campione alla stessa routine multimediale delle chiamate esterne. La sequenza esatta di presentazione a schermo resta da confrontare con l'originale in esecuzione.
- Il ramo nativo di `NEXTNODE` a `0x418d9e` memorizza il numero del record e i tre operandi nei campi della vista `+0x374` e `+0x378` e nelle globali `0x4a30e4` e `0x4a30e0`. A `0x147d` in `C02A.AEX` gli immediati sono 106, 2550 e 0. Occorre seguire le letture dei campi per ricavare la conversione dalla posizione della camera al panorama.
- L'evento `C02N1/INIT` inizia a `0x1510`. Con il flag 319 spento imposta `BRIGHT` a 75. Assegna sempre 0 a `INIT_DISPLAY` e controlla i flag 104 e 164 prima dell'opcode `0x11`. Nel PE, `BRIGHT` passa per il calcolo percentuale a `0x419103`, mentre `INIT_DISPLAY` modifica il bit 6 del campo `+0x1f2` a `0x4193d1`.
- Il campo `+0x378` viene avvolto modulo la larghezza della sorgente a `0x40d8c6`. La routine `0x40d7f0` lo limita al centro utile in modalità senza avvolgimento. Il campo verticale `+0x374` viene limitato a `0x40d78b`. `0x40d4b8` prepara gli estremi tra zero e l'altezza della sorgente meno l'altezza della finestra.
- Le globali iniziali a `0x49634c–0x496360` danno lo schermo 640×480, una tabella di 512 righe e una finestra di 600×300. Il ramo a `0x418381` sceglie la focale 498 per una fascia di 3072 pixel, 400 per 2560, 380 per 2432, 332 per 2048 e 300 per le altre larghezze. Il codice a `0x40a460` calcola lo scarto orizzontale con `atan(dx / focale) * larghezza / (2π)` e scala la riga verticale di `focale / sqrt(focale² + dx²)` rispetto alla mezzeria della sorgente. Il riferimento verticale in `0x40a533–0x40a56b` e la selezione delle righe a `0x40bcc2` applicano il primo operando di NEXTNODE come riga iniziale prima della proiezione. Per C02N1 il centro orizzontale è 2550 e la riga iniziale è 106. La stessa mappatura serve per i clic.

La routine a `0x401e49–0x401e57` calcola il margine per ciascun asse come metà della differenza tra schermo e finestra. La proiezione ScummVM applica questa configurazione ordinaria. Le modalità speciali e il confronto visivo con il processo Windows restano aperti. Il formato BDSV v3 include la riga iniziale e usa una riga verticale centrata quando si apre un salvataggio v1 o v2 privo di quel campo.
- Il test del bit 6 a `0x418432` evita la presentazione di ingresso quando il bit è impostato. La vista si aggiorna attraverso il ramo successivo a `0x418473`. In ScummVM `INIT_DISPLAY=0` rinvia la prima presentazione del PCX al primo aggiornamento.
- Nel ramo `SUBTITLE` a `0x4191aa`, l'operando viene moltiplicato per 15 e salvato a `0x496370`. La routine a `0x413819` confronta il risultato con un campo del contesto del filmato a `+8` prima di creare l'overlay. Questa osservazione suggerisce un riferimento temporale. L'unità e la provenienza del testo richiedono ulteriori verifiche.
- I quattro SSK di apertura e ritorno esaminati in `P1A` (`BS101A`, `CIN100A1`, `CIN100A2`, `W101A`) terminano all'ultimo pacchetto Smacker, senza una tabella di testo in coda. `GAMETEXT.TF` contiene 473 offset little-endian a stringhe terminate da zero. Il collegamento fra questa tabella e gli overlay dei filmati resta da identificare.
- L'opcode `0x11` a `0x419514` risolve l'operando tramite la tabella del contesto a `+0x3a` e azzera il bit 0 in due record di stato. Il comando `0x12` a `0x419569` imposta lo stesso bit. La routine nativa a `0x410a25` azzera il contatore degli eventi all'ingresso nel blocco e lo incrementa a `0x410a79` dopo ciascun record. L'handler di tipo 9 a `0x4189aa` usa quell'indice per compilare la tabella. I 408 operandi `0x11` e `0x12` dell'edizione esaminata rientrano tutti nell'elenco degli eventi del blocco che li contiene. L'indicizzazione da zero risolve 404 riferimenti a eventi di tipo 9 e quattro riferimenti a menu di tipo 7 in `C32A` e `C32B`. Gli indici 2 in `C01A/N1` e 5 in `C02N1` indicano rispettivamente `sullivan` e `runes`.

Come primo caso interattivo, `C02N1` ha un evento `ACTIVE` di tipo 8 a `0x156a` e due gestori `lighton` e `lightoff` a `0x1690` e `0x176e`. I due gestori condividono il rettangolo `(742,193) 37×47` e scrivono rispettivamente 1 e 0 nel flag 319. I comandi `0x11` e `0x12` alternano i gestori 3 e 4. L'abilitazione di `runes` dipende dai flag 104 e 164 e dallo stato della luce. Gli opcode `0x1b` in questa sequenza citano anche immagini BBM e PCX con coordinate, quindi richiedono un percorso di presentazione per le immagini di scena.

Nel PE, l'opcode `0x2e` a `0x41a700` chiama la proiezione della vista a `0x40bc58` e aggiorna la palette. L'opcode `0x25` a `0x41a3fc` passa nome e parametri a `0x414200`, poi aggiorna la presentazione in base alle coordinate della camera. I gestori della luce lo chiamano con il nome base `c02swch`. Per gli elementi visivi usano tra gli altri `c02s1d.bbm`, `c02s1e.bbm` e `c02s1a.pcx`.

I due BBM sono immagini `FORM PBM` non compresse da 16×36, con indice trasparente 255 dichiarato in `BMHD`. I PCX `c02s1a`, `c02s1b` e `c02s1c` hanno altezze di 100 pixel e larghezze di 696, 700 e 696 pixel. Ciascuna delle cinque palette differisce da quella di `c02s1.pcx` in una sola voce, evidenza utile per la composizione indicizzata. Per `c02s1d.bbm` e `c02s1e.bbm`, l'opcode `0x1b` passa 198 e 742, coerenti con la posizione del rettangolo dell'interruttore nel panorama.

Il ramo `PAGE` a `0x41908a` risolve 99 tramite il puntatore a `+0x364` della vista e 100 tramite `+0x334`. Il renderer ScummVM compone i casi 99 e 0 supportati nell'immagine sorgente. Per il campione `c02swch`, la routine a `0x414413` usa 100 se il parametro di volume è zero e conserva altrimenti il valore passato. Il record del clic usa 50 e valori posizionali zero.

Il gestore `runes` a `0x1820` imposta i flag 104 e 122, passa nove passi al ramo di dissolvenza a `0x44a3f0`, pulisce la vista e riproduce `jp102a.tsh` (`JP102A.SSK` su `P1A`). Al termine disegna `c02s1c.pcx` e disattiva l'indice 5. Il ramo `walk12` a `0x1655` prosegue invece al blocco `N2` a `0x1bc3`. Il suo `INIT` a `0x1bda` disabilita l'indice 7 se il flag 1 è acceso. Il cammino di ritorno a `0x1c10` seleziona il filmato con il flag 319 e torna a `C02N1`.

I gestori di camminata impostano `CENTERING` e `NEXTNODE` prima del filmato. `walk12` usa `c02w12.smk` e passa 2550 come coordinata orizzontale di ingresso. `walk21` usa `c02w21b.smk` con la luce accesa e `c02w21.smk` con la luce spenta e passa 990 come coordinata di ingresso. Il gestore `worldmap` a `0x18c4` invoca `0x1a` con identificatore 100. Nel PE il dispatch di questo identificatore passa da `0x407a6f` a `0x41ae3c`. I dettagli dell'ufficio usano anche `0x2a`, che avvia un altro blocco con il passaggio a `0x41a535`.

La mappa usa la tabella a `0x496718` con passo 372, indicizzata dal numero di mappa meno uno. Nel primo record i tre nomi a +0, +12 e +24 sono `wmap1a.pcx`, `wmap1.smk` e `wmap1.ltb`. Il contatore a +0x28 vale 5. Da +0x3c partono le voci di 24 byte con nome BBM, due coordinate e un ID di flag. La routine a `0x41af41` consulta il flag di ciascuna voce. Per la prima mappa gli ID 20–24 corrispondono nell'ordine a `c01a`, `c02a`, `c03a`, `c05a` e `c06a`. `BD.AEX` abilita i primi due alla nuova partita. Resta da ricostruire la scelta della mappa e il passaggio dalla selezione al relativo script.

Il valore iniziale del numero di mappa a `0x49636c` è 1. Il ramo `CD` chiama `0x403fe9`, che risolve il nome della sezione, divide il valore positivo per 100 e salva il resto come numero di mappa. `DISKGEOG.DEF` descrive lo stesso formato. I PCX, SMK, LTB e BBM della prima mappa sono in `BDAHLIA/INTERFAC/WMAP`.

In `C02A.AEX`, gli eventi `phone`, `center_drawer` e `file_cabnet` chiamano rispettivamente i blocchi di tipo 0 a `0x1e9b`, `0x22f0` e `0x2625`. Il campo a +5 dei blocchi punta alle risorse `c02z13.pcx`, `c02Z4.ssk` e `c02Z9.ssk`. Il gestore `leave` del cassetto centrale contiene `0x2f` a `0x2317`, mentre `coi_article` richiama il blocco a `0x2394`.

Il dispatch di `0x2f` nel PE a `0x41a7c8` restituisce immediatamente -11. Il lettore ScummVM lo rappresenta come ritorno dal dettaglio. I cinque dettagli semplici `books`, `booksa`, `vase`, `skull` e `vase2` hanno un singolo gestore di uscita e usano PCX 600×452. I rettangoli usano coordinate con segno, incluso l'angolo (-5,-70).

Nel PE italiano, `0x401e37–0x401e57` centra la finestra standard di 600×300 sullo schermo 640×480. La registrazione a `0x411102–0x411121` somma le globali `0x49e180` e `0x49e184`, cioè (20,90), alle coordinate firmate degli hotspot. Il telefono e i documenti usano questa origine anche quando la loro immagine ha un'altra altezza. Per il fascicolo di Finster l'immagine inizia a (20,15), quindi usare l'origine dell'immagine spostava le aree 75 pixel in alto. Per C02A e C17A lo scarto era di 76 pixel e per C06B di 50. Il ramo del filmato a `0x416e5a–0x416e7a` usa le stesse globali per gli offset positivi, inclusi gli inserti Smacker del disco telefonico. L'inventario inizializza un suo spazio locale a `0x408665–0x40868c`.

Il dettaglio del rapporto su Santini `C31A:0x284c` usa C31Z1A/B/C.PCX. Sullo schermo 640×480 l'area per sfogliare (`0x28c4`) misura (405,14)–(520,461) e il colloquio con Merylo (`0x29ab`) occupa (167,63)–(397,459). L'indizio di C33A (`0x29d5`) copre (187,94)–(482,202). Nel PE italiano `0x44e9c7` inserisce ogni area in testa alla lista e `0x44efc9` restituisce la prima area attiva sotto il puntatore. Nell'intersezione al margine destro della terza pagina il motore seleziona l'indizio. Il clic riproduce VO331A, imposta il flag 53 e disattiva la sua area. Il record HOTSPOT contiene una stringa vuota, quindi il puntatore cambia senza mostrare un'etichetta. Evidenza REA per la ricerca nella lista `ev_000adad1c0ebb7c21dd1101e9ca9c7a4f6c18e54e31c9be062e950410f1afb5b`.

Il gestore `coi_article` nel cassetto centrale chiama `0x2394` a `0x233a`, poi usa un record `0x1b` con primo byte di opzione a 1 per `C02Z4A.PCX`. Nel PE il ramo a `0x419ded` traduce questa opzione nel valore 0x20 passato al lettore multimediale. Il PCX ha dimensioni 600×300, coincidenti con il fotogramma del cassetto. Il percorso implementato ripristina questa immagine dopo la chiusura dell'articolo. `nazi_notes` e `pensky_notes` sono invece blocchi nominati di tipo 2, con eventi di navigazione fra pagine.

`nazi_notes/INIT` a `0x23e0` disegna la prima pagina e imposta 301 a vero e 302–304 a falso. L'evento destro a `0x2570` attiva progressivamente 302, 303 e 304. Il sinistro a `0x2495` disattiva i flag nell'ordine inverso e chiude quando rimane soltanto 301. Il comando `0x13` cambia il puntatore del gestore sinistro tra gli ID 11 e 9. `pensky_notes/ACTIVE` a `0x29cb` usa `0x30` con argomento 20 prima della presentazione successiva.

Il dispatch di `0x30` a VA `0x41a7ce` moltiplica l'operando con segno per 100 e confronta il tempo tramite `0x446704`, che chiama l'import `_AIL_ms_count@0` di `mss32.dll` attraverso IAT `0x4b8550`. Il valore 20 attende quindi 2000 millisecondi, senza modificare l'inventario. Il record `0x1b` successivo a `0x29d0` cita `vo102h.wav`, riprodotto sul canale voce nel runtime ScummVM. La variante PE è quella identificata in questo documento. L'interruzione e la sovrapposizione dell'audio richiedono confronto con il runtime originale.

La configurazione dei puntatori a `0x402c70` costruisce record di 14 byte da `0x49ee40`. L'indice 0 carica `mouse9.bbm`, il 9 `mouse0.bbm`, gli indici 1–8 e 10–22 i file con lo stesso numero. Il record di hotspot AEX contiene l'ID a +15. `0x13` a `0x4195be` modifica l'ID dell'evento tramite `0x450423`. Il cursore 11 usa il centro dell'immagine; il 10 usa il centro del bordo superiore; il 9 usa l'angolo superiore sinistro.

Le strisce MOUSE0 (390×24) e MOUSE9 (315×28) sono PBM compressi ByteRun1, con 15 fotogrammi orizzontali. La configurazione passa 15 e 20 a `0x449c5c`. Il percorso `0x449f2c` passa la frequenza a `0x471d3c`, che la usa per registrare il timer a `0x442704`; quest'ultimo divide 1000 per la frequenza. L'intervallo è dunque 50 ms. Analisi Ghidra 12.1.4, evidenze `ev_5a6a40a9272ef177721920535d7f4abd553bce7a8c8b1f0933161fe2fb4fce47` e `ev_933543c01d468a4dbcf1804e9c3b9b6e1cbb496066fbaf505bb59302d1d70be9`; la copia originale rimane immutata. La gestione ScummVM usa il cursore generale MOUSE23 fuori dalle aree dei documenti; il confronto visivo nel runtime originale resta aperto.

## Disponibilità delle scelte e prima mappa

Il ramo `0x35` a `0x41a97f` risolve l'indice del menu nella tabella del contesto a +0x36 e chiama `0x41acf9` in modalità 2. Quest'ultima percorre condizioni, ELSE, CHOICE ed END; si ferma al primo risultato positivo. Il controllo riguarda la disponibilità di una risposta secondo le condizioni correnti, non una cronologia di risposte scelte. Il comando di apertura `0x18` a `0x4198ac` usa la stessa tabella, in modalità 4. In C01A sia N1 sia il blocco finster chiamano il proprio menu con indice locale 1. Il campo a +7 dell'intestazione del menu non è usato come identificatore globale nel motore. L'INIT N1 passa da nessuna disabilitazione alla disattivazione dell'evento 2 quando tutte le condizioni del menu risultano false. La valutazione conserva limiti di profondità e di lavoro anche nei riferimenti fra menu.

Il gestore `worldmap` di C02N1 esegue `0x1a` con ID 100, ripristina la palette con `0x22` opzione 1 e aggiorna la vista. Il ramo nativo a `0x41a162` distingue il ripristino (`0x44a390`) dalla dissolvenza verso il nero (`0x44a3f0`). La mappa passa da `0x41ae3c` a `0x41b0cf` per i numeri 1–6, 8 e 9. I flag 256 e 257 hanno percorsi speciali ancora non implementati. L'ID 100 non identifica direttamente la variante: quella corrente è conservata a `0x49636c`.

La prima mappa usa WMAP1A.PCX (600×450). Le destinazioni della tabella `0x496718` sono c01a (x180,y204,flag20), c02a (356,216,21), c03a (0,195,22), c05a (380,92,23), c06a (178,66,24). Gli indici del tavolo sono ordinati come (y,x). La selezione deriva il nome dello script dalla risorsa BBM, esclude il luogo corrente a `0x41b660` e imposta il trasferimento a `0x41b67c`. La variante ScummVM si limita a questa prima mappa; le altre tabelle e la selezione tramite CD restano aperte.

La routine `0x407210` applica WMAP1.SMK (300×224) come maschera di luce raddoppiata per ciascun blocco 2×2 dello sfondo. Il file WMAP1.LTB contiene 32×256 byte: l'indice è `(livello << 8) + coloreSorgente`. Il valore 255 conserva il colore della sorgente; le righe esterne usano il livello 31. I primi fotogrammi originali usano indici 0–31. La mappa ScummVM decodifica e ripete il filmato, mantenendo la palette del PCX; la fedeltà della composizione quando il mouse seleziona una foto resta da confrontare visivamente con il runtime originale. Evidenza Ghidra 12.1.4 `ev_a87e921a3a78e2a07c13fd4590f53540177b915d647b3ae23fa741c7803128d0`, nella variante PE identificata sopra.

Le 83 BBM nella cartella WMAP italiana usano PBM a 8 bit con indice trasparente 255. Le 40 immagini di larghezza dispari hanno un byte di allineamento per riga dopo la decodifica del BODY. C01A.BBM è larga 201 pixel con righe da 202 byte. C05A.BBM è larga 219 pixel con righe da 220 byte. La stessa regola vale per le foto aggiunte dopo lo sblocco e per T02.BBM, che usa un BODY non compresso. Il decoder esclude il byte di allineamento dalla superficie prima della composizione e dell'applicazione della luce.

## Ripresa: ACTIVE e NOTEBOOK

La stringa riservata ACTIVE a `0x48ed9c` viene confrontata a `0x418f41`. Il ramo da `0x418f55` consulta il byte +0x1f del contesto: se punta a un evento nella prima tabella, aggiorna il bit 1 del record a passo 37; altrimenti usa la seconda tabella a passo 10. Da `0x418fc7` il valore zero imposta il bit 0 del contesto dello script a +0x140, il valore nonzero lo cancella. Questi effetti devono essere collegati al dispatch e alla ripresa dei gestori, senza trattare ACTIVE come un flag numerico della storia.

NOTEBOOK a `0x48ed93` passa dall'assegnazione a `0x418f18` alla routine `0x4164c1`. Questa carica il testo del taccuino tramite `0x4163cd`, aggiunge due newline, il testo indicizzato tramite `0x4167d4` e un newline, poi salva tramite `0x416447`; il nome nativo è `bdahlia.txt`. `0x4167d4` accetta indici da 1 al conteggio della tabella e accede all'offset `(id-1)*4`. In C01A/invitation il valore è 321. Il port dovrà conservare il taccuino nello stato della partita e nei salvataggi ScummVM, senza scrivere questo file nei dati originali. Evidenza Ghidra `ev_7a76596cf2d2979758a40feb3f2e8893cc5edcfddc4f53547892e2ad30127044` e `ev_936a1464611623eca2ec141daa7ebc090b3ea012e8737d8453cd94d239b84d0c`. Il taccuino non è ancora implementato.

## Scelta e ripresa del gestore

Nel PE Windows già identificato, la tabella a `0x496624` instrada `0x18` a `0x4198ac`. Il ramo a `0x419900` usa il riferimento locale per trovare il menu, poi chiama `0x41acf9` in modalità 4. Il ramo CHOICE a `0x41968a` valuta prima la condizione a `0x41969b` e consegna testo e destinazione a `0x410b01` in modalità di raccolta. In modalità 2 restituisce la disponibilità della scelta. Gli indirizzi sono verificabili con `tools/inspect-pe-range.py`.

Nei record su disco di C01A, il menu di N1 inizia a `0xa0c` e la chiamata è a `0xb09`. Le tre CHOICE sono a `0xa19`, `0xa45` e `0xab3`. Il riferimento al testo è a +6 e i due salti a +8 e +10. Il primo salto apre il corpo selezionato. Il secondo consente di cercare altre scelte senza eseguire il corpo. Nei casi verificati ogni corpo termina con END di tipo CHOICE e destinazione zero.

L'interprete enumera le voci dalle condizioni correnti, rivalida la selezione prima di eseguirla e conserva l'indirizzo della chiamata per riprendere l'evento con lo stato aggiornato. La modalità 7 controlla due scelte filmate, l'esclusione di una scelta consumata e l'azione di disabilitazione all'esaurimento del menu. La richiesta dei documenti dipende ancora da ACTIVE e dalla ripresa dopo il dettaglio annidato. L'operando di risposta `0x37`, i menu annidati e il collegamento con l'interfaccia restano aperti.

Il punto di ripresa vale anche per la chiamata a un dettaglio `0x2a`. La routine PE a `0x41a535` legge l'offset del blocco e a `0x41a54d` chiama `0x414ed6` prima di restituire il controllo. Il gestore dell'articolo a `0x233a` in C02A chiama il blocco `0x2394` e soltanto dopo esegue il ripristino dell'immagine a `0x2340`. Nel port la continuazione conserva evento e offset d'istruzione, oltre al limite del corpo nel caso di una scelta. I cassetti riprendono con lo stato restituito dal documento. Questo percorso accetta attualmente un ripristino PCX come azione successiva.

`GAMETEXT.TF` inizia con un conteggio a 32 bit little-endian, seguito da altrettanti offset assoluti a 32 bit. Nell'edizione verificata sono 473. La voce 321 punta all'offset 5522 e contiene 58 byte prima del terminatore. L'INIT dell'invito in C01A esegue NOTEBOOK 321 a `0xd74` soltanto se il flag 318 è falso, poi imposta 318 a `0xd89`. Il lettore verifica indici, confini della tabella e terminatore. ScummVM registra l'annotazione in memoria quando il documento si chiude e offre un elenco consultabile con J. Il formato dei salvataggi e l'aspetto originale del taccuino restano aperti.

Nel dialogo di C01A/N1, la scelta a `0xa45` imposta ACTIVE a zero a `0xa71` e chiama il fascicolo a `0xa7f`. Dopo il ritorno esegue nero, pulizia, aggiornamento e ACTIVE a uno a `0xa9e`. Il ramo nativo della stessa variante Windows a `0x418f55` aggiorna il bit 1 dell'interazione corrente e quello a `0x418fc7` gestisce il bit 0 del contesto. L'host del panorama applica la parte relativa all'interazione corrente e gestisce il blocco dell'input con una finestra modale. Dopo la scelta riprende il chiamante a `0xb0e`, che può disabilitare l'area se il menu è esaurito. Il contesto nativo generale e il comportamento nei menu annidati richiedono ulteriore verifica.

## Rapporto e dialogo annidato in C01A

Nella variante Windows identificata sopra, il rapporto a `0xc46` è un dettaglio PCX con INIT a `0xc54`. L'INIT disattiva l'evento 1 se è già avvenuta una delle due scene BS101C1 e l'evento 2 se è avvenuta BS101IC2. L'evento 1 imposta il flag 23 a `0xcb3` e chiama il blocco a `0xdd8` da `0xcc1`. Il suo ACTIVE può riprodurre BS101IC1 a `0xdfc` prima di aprire il menu a `0xe18`. Dopo la scelta riprende a `0xe1d` e chiude il dettaglio a `0xe2d`. Il rapporto rivaluta la disabilitazione a `0xcc7`. L'evento 2 imposta il flag 22 a `0xd07`, riproduce BS101IC2 e disabilita la propria area. La prima mappa associa i flag 22 e 23 a C03A e C05A. Gli offset AEX sono riproducibili con `tools/disassemble-ages.py`.

In C03A, l'INIT di start a `0x18b9` precede il blocco N1 a `0x194e`. Se PM103A è ancora falso, la chiamata a `0x18fd` lo riproduce e lo registra nella lista delle scene. Se è vero, la chiamata a `0x191e` sceglie W103A. NEXTNODE a `0x192a` imposta 106 e 1255. Il gestore del dialogo apre il menu a `0x1a71`, la mappa passa da `0x1ab7`.

Per C05A, nel PE con SHA-256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43` la tabella a `0x496624` punta a `0x419f66` per `0x1c` e a `0x41a482` per `0x28`. Il primo ramo consulta lo stato della scena tramite `0x416736`, salta la scena già registrata, altrimenti chiama il percorso multimediale a `0x416d4c` e poi registra la scena. Il secondo esegue una ricerca audio a `0x413bdd` attraverso `0x4142cd`, aggiorna i parametri e, con transizioni a zero, chiama `0x44926c` con lo stesso livello sui due canali. In C05A la risorsa è C04AMB e il valore è 50. Restano da implementare il ciclo di vita del campione e il nuovo ingresso.

## Audio e filmato d'ingresso di C05A

In C05A, il comando `0x25` a `0x1848` avvia C04AMB con il byte di ripetizione a +9 e livello iniziale zero, interpretato come 100 dal nativo a `0x414417`. Il ramo a `0x41447a` controlla il bit di ripetizione e configura il campione prima della riproduzione. A `0x1874`, `0x28` imposta il livello 50 del campione già avviato con gli altri parametri a zero. La transizione ScummVM conserva un campione ambientale in ripetizione, lo ferma quando cambia script e scarta quello nuovo se l'ingresso fallisce. Restano da implementare i parametri diversi da zero e più campioni contemporanei.

Il record `0x1c` a `0x1864` legge il nome cin104a dalla tabella simboli e la risorsa CIN104A.TSH dalla tabella multimediale. L'alias locale CIN104A.SSK viene risolto dal caricatore. La scena registrata nella lista AGES evita la riproduzione a una visita successiva. Il ramo dopo `0x1891` usa HF105A come condizione e sceglie il filmato indicato dai dati. Le istruzioni sono verificabili nel PE con l'impronta riportata sopra e in C05A.AEX.

## Menu annidato di C05A

Nel menu principale a `0x1933`, la CHOICE a `0x195e` usa l'operando `0x35` a `0x196a` per chiedere se il menu locale 2 abbia risposte disponibili. Se selezionata, riproduce HF105IB e apre il menu 2 con `0x18` a `0x1974`. La CHOICE a `0x19b2` in quel menu imposta il flag 24 a `0x19c4` e chiama HF105IB2. Il motore conserva l'indirizzo di ripresa del menu padre e del gestore del clic. Il sottomenu restituisce il controllo con i flag e le scene aggiornati. Il limite di 128 passaggi impedisce a una catena ciclica di bloccare il gioco. Il flag 24 abilita la foto di C06A nella prima mappa.

### Dialoghi di C06A

Nella stessa edizione, il gestore di N1 a `0x14c1` prova la disponibilità del menu 0 a `0x14d1`. Quando è vuoto, imposta la modalità sottotitoli 3 e la chiamata a `0x14e4` riproduce DW106PB. Altrimenti la chiamata a `0x14f7` apre il menu. La scelta a `0x1437` richiede che DW106IA, GF106IA e DW106IB siano tutti falsi. Riproduce DW106IA. La scelta a `0x1483` richiede che DW106IB sia falso e riproduce DW106IB. Il flag di scena così registrato entra nella condizione della scelta di Sullivan a `0xab3` in C01A, che può attivare il flag numerico 105.

In N3, l'INIT a `0x1694` disabilita il punto interattivo 2 quando il menu 1 è vuoto. Lo stesso controllo è ripetuto a `0x171c` al ritorno dal menu. La scelta a `0x16c9` richiede che E106IA e GF106IA siano falsi, quindi la chiamata a `0x16eb` riproduce E106IA e aggiorna lo stato della scena.

### Passaggio verso CD1B

In C02A, la condizione a `0x1426` seleziona il blocco `desk_note` a `0x14a1` quando il flag 1 è falso, la scena JP102PH è avvenuta e sono impostati i flag 100, 102 e 105. In C03A un ramo imposta 102 a `0x1f4e`; il ramo di Sullivan discusso sopra imposta 105. Il blocco `desk_note` invoca il comando 108 a `0x14b8` e ha un'area di uscita che trasferisce a CD1B a `0x14e3`. Nel PE, 108 passa da `0x407bc6` a `0x40fb9e`, con la stringa `Emergency Save Game` a `0x48e4ad`. L'INIT di CD1B a `0x0462` usa lo stesso comando, aggiorna i flag della nuova fase e trasferisce a C09B a `0x0507`. DISKGEOG.DEF assegna a CD1B il valore 202 (sezione 2, mappa 2).

Il dettaglio `gun_drawer` a `0x221a` invoca il comando 0 con argomento 100 a `0x2231` nel gestore ACTIVE. Il comando passa da `0x407750` a `0x41bd2c`, che legge lo stato del flag in ingresso a `0x41bd56` e lo imposta a `0x41c231` tramite `0x416625` quando viene azionato il controllo con ID 1001. La vista del cassetto, il primo piano della lista e la sovrimpressione usano C02Z11B.PCX, C02Z11A.PCX e C02Z11C.BBM, cercati nel pacchetto `P0/PUZZLE.PL`. Il flag 100 può sbloccare la prosecuzione del clic sul cassetto a `0x1cc7`, dopo il ritorno dalla chiamata a `0x1cc1`. Il ramo con il flag già impostato apre `todo_list_drawer` a `0x224d`, che a sua volta può aprire `todo_list` a `0x22b8`.

Nel PE italiano il controllo 1000 a `0x41be49` posiziona il foglio in (174, 84) rispetto al cassetto. Il segmento impostato a `0x41bed0` termina in (129, 36). Il ciclo `0x41c056–0x41c148` usa il movimento verticale del mouse per far scorrere la BBM lungo il segmento, poi `0x41c1f1` aggiorna la posizione al rilascio. Il ramo `0x41c14d–0x41c187` tratta uno scarto fino a un pixel come clic e apre il primo piano. Il controllo 1001 ha origine (246, 174) e dimensioni 164×66. Il porting verifica anche i pixel trasparenti della BBM, così il revolver si può raccogliere dalla sua zona solo quando il foglio si è spostato e il punto è scoperto.

Il foglio è alto 234 pixel e parte dalla riga 84 rispetto all'origine del cassetto. Il porting ritaglia il disegno e la presa del foglio entro i 600×300 pixel di C02Z11B.PCX. Le bande della schermata restano fuori dall'area del dettaglio.

Nel PL, l'intestazione inizia con il conteggio LE a 16 bit e l'offset LE a 32 bit dell'indice in coda. Ogni voce contiene l'offset LE a 32 bit, il nome di 8 byte, l'estensione di 4 byte e 4 byte ancora da interpretare. I 30 pacchetti esaminati in questa installazione hanno indici ordinati con offset distinti e il primo contenuto a `0x0a`. In P0 la tabella inizia a `0x570d1`. I tre membri partono rispettivamente a `0x0a`, `0x296fb` e `0x4efd3`, con dimensione data dalla voce successiva o dall'inizio dell'indice.

Per i record `0x1b` del cassetto, i byte di opzione +10 e +11 passano dalle verifiche a `0x419e07` e `0x419e14` a `0x416c94`. I rami di quest'ultima routine usano le stringhe di debug PLAY_CLEAR, PLAY_SAVE e PLAY_SAVE_SPIN a `0x48ec90`, `0x48ecaf` e `0x48ecba`. Il lettore AGES accetta i due valori booleani e il percorso attuale presenta i media del cassetto al centro. Le opzioni di composizione e la posizione durante il trascinamento sono ancora da confrontare con il runtime originale.

Per JP102PH, il comando 90 richiamato dal telefono a `0x1ed8` collega il gestore nativo a `0x407766` e `0x41c624`. Il caso del comando 90 sceglie la tabella a `0x4974a4`, sei dword che valgono 2, 6, 7, 4, 0 e 4. Il confronto avviene dopo la sesta cifra da `0x41c80c` a `0x41c845`. Per un numero errato, la routine confronta anche con `0x4974bc` e imposta 301 a `0x41c788` nel caso speciale. Lo script gestisce le risposte nei blocchi `good_call` a `0x1eea` e `bad_call` a `0x1f48`.

Il dispatch di `0x1f` da `0x41a0ae` accumula le alternative e quello di `0x20` da `0x41a0d3` ne sceglie una. Il ramo errato usa JP102PHA o JP102PHB e ripristina il tono dopo la risposta. Il ramo corretto usa JP102PH alla prima chiamata e JP102PHB alle successive. La routine `0x419eee` aggiorna lo stato del simbolo associato a `0x1b`; questa semantica permette a JP102PH di soddisfare il controllo di `desk_note`. Nelle animazioni dei tasti `0x1b` fornisce le coordinate nel dettaglio. Gli opcode `0x27` e `0x26` si risolvono rispettivamente in `0x4142a6` e `0x413ed3`. Nel telefono interrompono il tono durante la composizione e all'uscita.

### Seconda sezione e seconda mappa

Il blocco fisso di C02A usa TRN102A.TSH, conserva il fotogramma finale e continua a CD1B attraverso il rettangolo definito a `0x14ca`. La routine nativa `0x403fe9` recupera la geografia a `0x404008`, conserva il resto della divisione per 100 come numero di mappa a `0x404021` e conserva il quoziente come sezione a `0x404034`. Il valore 202 si risolve in P1B con `path2` nella sezione DRIVES di BD.INI. ScummVM verifica il marcatore `_DISKID.ID` e cerca i media nella sezione prima dei ripieghi già supportati. Il comando 108 usa il salvataggio automatico configurato in ScummVM quando è pronto il panorama di destinazione. Il momento esatto e il caricamento dei salvataggi d'emergenza vanno collaudati nel gioco.

La seconda mappa del PE comincia a `0x49688c`. Usa WMAP1B.PCX con la stessa animazione WMAP1.SMK e tabella WMAP1.LTB della prima. Le sei foto selezionabili sono C02B (x356, y218, flag 25), C03B (0,195,26), C06B (179,66,27), C07B (381,93,28), C08B (0,52,29) e C09B (181,210,30). Le sovrimpressioni a +0x114 sono C07B1 (378,91,28) e C08B1 (0,51,29). L'INIT di CD1B attiva 25, 26, 27 e 30 e disattiva 20–24. In C09B, INIT a `0x306d` conduce a C09N1 a `0x30e1`; il comando mappa nella vista è a `0x3484`.

Le due varianti successive iniziano a `0x496a00` e `0x496b74`. Condividono WMAP2.SMK e WMAP2.LTB e usano WMAP2A.PCX e WMAP2B.PCX. Le sei foto della variante 3 usano i flag 31–35 e 38. Le sette foto della variante 4 usano 39–45. WMAP3 e WMAP4 si limitano al ritorno con il comando 999 a `0x042a`. Il modo 30 collauda entrambe le presentazioni e la disponibilità indipendente dei luoghi.

La scelta di una foto diversa dal luogo corrente imposta il risultato −3 a `0x41b6b5`. Il comando 100 controlla quel risultato a `0x407a78`, costruisce `wmap%d.aex` con il numero della sezione disco a `0x4a0560` e chiama `0x41179e` prima del trasferimento. Il comando 999 restituisce −4 da `0x407c97`, terminando lo script ausiliario a `0x4117fb`. WMAP1 si limita al ritorno. In WMAP2, GF106IA e HS109IC controllano due gruppi indipendenti di flag. Ogni trasferimento imposta il primo flag mancante dei gruppi 320–322 e 323–325 per cui la scena richiesta è stata vista. Il ramo di HS109IC inizia a `0x04d2`, assegna 325 a `0x0536` e raggiunge il ritorno a `0x0552`. Restare nel luogo corrente o chiudere la mappa lascia i flag invariati.

### Biblioteca C09B

Il gestore di Helen a `0x343e` apre il menu a `0x313c`. Le prime due scelte a `0x3149` e `0x3167` riproducono HS109IA e HS109IB e registrano le scene. Il prerequisito HS109ID è verificato a `0x30f8`; finché è falso, l'INIT disabilita il punto interattivo 5. Il cammino, quando disponibile, chiama HS109IE1 tramite il blocco esterno a `0x43d5`, poi trasferisce dal blocco `0x30e1` a N2, `0x3525`. Il ritorno riproduce C09W21 e usa la coordinata 10. La scelta a `0x3224` può trasferire a N2 direttamente dal dialogo. I dettagli `shelf`, `shelf2` e `chalkboard` usano C09Z5, C09Z6 e C09Z11 e ritornano con il comando `0x2f`.

La scelta sulle rune a `0x3185` richiede il flag 325 e la scena HS109IC, e si esaurisce quando riproduce HS109IC1. La rilettura del libro a `0x31e1` richiede HS109ID. Tra i filmati HS109D2A e HS109D2B apre `read_book1` a `0x39b7`. Questo blocco usa sei pagine C09Z1A–F, flag 301–306, due aree laterali di uscita e lo stesso effetto PAPER.WAV in entrambe le direzioni.

Il ramo originale `use_inventory3` a `0x3381` riproduce HS109IC. `use_inventory1` a `0x32e9` riproduce HS109ID e apre lo stesso libro, mentre `use_inventory2` a `0x332e` apre un altro dettaglio. L'inventario nativo elenca i flag 100–159 a partire da `0x4090e6`. L'indice oggetto è il flag meno 100, con il nome nella voce 200 + indice di GAMETEXT.TF. La voce 260 + indice definisce le destinazioni e il suffisso di `use_inventory%c` formattato a `0x408dfe`. In questa edizione le voci 261 e 262 associano gli oggetti 1 e 2 a C09N1, e la voce 264 associa l'oggetto 4 a C09N1 ed E13Z7. Il controllo a `0x4090ad` usa il flag 160 + indice e la chiamata a `0x408cef` lo imposta prima del segnale. Il motore ScummVM interpreta le forme semplici con suffisso e gestisce le chiamate annidate del segnale. L'opcode `0x3b` a `0x41ab34` termina l'istanza concorrente di un evento nell'originale. Nel percorso collaudato, il dialogo e l'uso dell'oggetto sono modali.

Nel PE italiano `0x40869a–0x40869f` prepara l'area dell'oggetto da 500×452 e `0x408bf0` avvia il blocco AGES selezionato. INVENTOR.AEX usa blocchi di tipo 0 per immagini e clip, tipo 2 per costruire la vista tramite INIT e tipo 4 per le pagine scorrevoli. INV7 a `0x16eb` passa a INV7B e riproduce INV7.SMK. INV18 a `0x1af8` seleziona l'immagine o il filmato secondo le chiavi già prese. INV30 a `0x21f3` inizializza e sfoglia sette pagine, e INV39 a `0x262c` sceglie la ricevuta secondo la scena registrata. ScummVM usa i rettangoli nello spazio locale dell'inventario, aggiorna l'elenco al comando 101 e conserva i flag di pagina fuori dallo stato della scena.

Il PE chiama il gestore del revolver a `0x408aa2` finché il flag 126 è spento. Il gestore a `0x41c290` legge PINV0/PUZZLE.PL e disegna lo sfondo a (0,0). Il ramo a `0x41c3b5–0x41c3d1` posiziona la maschera a **x=48, y=141**. Il blit a `0x41c4f1–0x41c510` posiziona i fotogrammi a **x=48, y=140**, con X in EDX e Y in ECX. I colori degli indici usati dai sei fotogrammi corrispondono alla palette dello sfondo. Il trascinamento converte ogni dieci pixel verticali in un fotogramma a `0x41c4cb–0x41c4e9`. Un rilascio anticipato richiude l'impugnatura a `0x41c55c–0x41c5b6`. Dopo l'apertura completa, l'hotspot a `0x126d` apre INV0A.PCX. L'evento a `0x12a7` assegna il flag 126 e mostra INV0B.PCX.

### Percorso da C06B a CD2A

Il comando 4 del telefono di C06B condivide il gestore del comando 90 di C02A. Da `0x41c691` usa il gruppo di sei cifre a `0x497474`. Il ramo `good_call` di C06B apre l'immissione del nome con `0x19` a `0x135c`. Le tre espressioni `0x37` a `0x137c`, `0x13a0` e `0x13c4` confrontano la risposta e possono impostare 208. Il dispatch originale di `0x37` a `0x41aa8b` legge la risposta dal campo `+0x172` del contesto script. Per le opzioni di questo gestore, `0x416508` ignora i caratteri non alfanumerici e confronta senza distinzione tra maiuscole e minuscole. Il test di 208 a `0x13de` precede l'assegnazione 28 che rende selezionabile C07B.

Le due aree della cabina in N5 trasferiscono al blocco di tipo 4 N6, a `0x11a1`, con C06S6.PCX di 1024×768. Il ramo nativo di tipo 4 parte da `0x418635`. Il renderer di questa vista passa le coordinate dei campi `+0x374` e `+0x378` a `0x40df38` attraverso `0x40c15f`. ScummVM usa il ritaglio dell'immagine e converte il clic nelle coordinate della sorgente. Il confronto visivo con l'originale resta aperto. La vista apre il telefono a `0x1200` e torna a N5 quando il segnale registra JP106H. Una risposta errata riproduce JP106G e lascia disponibile il telefono.

C07B assegna l'oggetto 3 a `0x1a5e` nella vista C07Z2. Il chiamante a `0x17da` applica la sovrimpressione sul panorama e disattiva il punto di raccolta prima di aprire C07Z2A. L'oggetto `inv3` in INVENTOR.AEX alterna INV3A e INV3C con il flag 331. La prima lettura del retro assegna il flag 29 a `0x1521` e sblocca C08B. La raccolta e l'ispezione dell'oggetto sono collaudate nel modo 24.

Il percorso verso C07N2 passa dalla verifica di EE108IA e del flag 123 a `0x1648`. Il segnale `use_inventory` a `0x1c97` può trasferire a C10B da `0x1cbe`. La destinazione originale della foto di Ernie è definita nella voce 266 di GAMETEXT.TF. Il trasferimento verso CD2A è a `0x10fd` in C10B. Questi passaggi richiedono ancora implementazione e collaudo.

In C03B N1 a `0x0c80`, l'INIT controlla il possesso della foto P7. Il gestore interattivo a `0x0d10` apre il menu, con scelta a `0x0cd6` che riproduce PM103ID. Il modo 26 verifica che Merylo sia bloccato senza foto, che il dialogo lo esaurisca e che PM103ID permetta a `use_inventory` in C07N2 di restituire la destinazione C10B con LF107IB.

Il motore ora esegue entrambi i rami tramite l'inventario. La voce 266 usa il nome semplice `c07n2`, che genera `use_inventory`. Il ramo di rifiuto riproduce LF107PA e azzera il flag 166 a `0x1cd9`. Il ramo positivo conserva 166 e riproduce LF107IB prima di eseguire C10B. L'INIT del panorama a `0x0a30` usa l'argomento letterale `croshair.bbm` con lo slot 24. Il comando 109 passa da `0x407bd8` a `0x449c5c`. Il modo 27 verifica il trasferimento e la selezione del disco.

In C10B i blocchi di tipo 1 portano il nome di una risorsa Smacker. N2B a `0x0ce6` invoca il comando 9 con argomento 2. N3B a `0x0f41` lo invoca con argomento 3. Il dispatch di 9 a `0x4077bd` registra il callback `0x41e95c`. Il callback apre `P9/PUZZLE.PL` e carica `C10S%uAM.SMK`. A `0x41ea78` sottrae l'origine della vista dal puntatore, dimezza entrambe le coordinate e confronta l'indice della maschera con `0x20` a `0x41eaa1`. Alla conclusione del clic AGES invia `win` a `0x41ea36`. Le due maschere misurano 300×228, mentre i filmati corrispondenti misurano 600×452. La maschera di N3B ha un fotogramma aggiuntivo.

Il passaggio da N1 a N2 usa `CENTERING(106, 2196)` a `0x0aaf`, C10W12 a `0x0abd` e il trasferimento a `0x0acd`. In N2 il gestore generale a `0x0c09` copre anche il bersaglio a `0x0c70`, che ha origine locale (209, −5) e dimensioni 24 × 30. Nel PE italiano, `0x411102–0x411121` somma (20, 90) ai rettangoli AGES. L'area specifica ha precedenza e cade a (229, 85) sullo schermo, sopra la valvola del tubo. In N3 lo stesso calcolo porta il rettangolo a `0x0ebf` in (438, 356), sopra la bottiglia. Il filmato resta centrato a (20, 14), origine separata che P9 usa per la maschera a `0x41e9bc–0x41e9e3` e `0x41ea78–0x41eaa1`. I modi 129 e 135 usano punti scelti sull'immagine originale rispettivamente in (233, 100) e (465, 379), poi verificano il colpo guidato dalla maschera e il trasferimento a C12A.

I gestori `shoot` chiamano `bullets` a `0x1113`, che imposta in ordine 301–306 e cancella i rettangoli con il comando `0x2d`. Questo comando legge colore, y, x, altezza e larghezza nel ramo a `0x41a67f`. Il ramo `loose` usa `EXIT_SAVE = 0`, letto dal PE a `0x41940f`, e restituisce il controllo. `win` a `0x1099` imposta 121 e trasferisce a CD2A con un nome senza estensione. CD2A toglie le vecchie destinazioni e porta in C12A. Il PE scrive `toolbar` nel contesto a `0x418ed8`. Il modo 29 esegue la scadenza senza clic e un colpo trovato nella maschera originale, fino alla scena C12A/N0. Rimane il confronto visivo e il collaudo di tutti i rami di navigazione e sconfitta.

### Dialogo e primo panorama di C12A

Il blocco di tipo 1 a `0x1daa` mostra C12S0.SMK. L'area a `0x1f29` richiama il menu 0. Le due scelte verificano la disponibilità dei sottomenu 1 e 2. La risoluzione di uno dei sottomenu può svuotare il menu 0, perché entrambe le scelte superiori richiedono entrambi i sottomenu. Il ramo a `0x1f47` prosegue allora con PM212B una tantum, C12W1 e NEXTNODE (106, 2550) verso N1. Il modo 31 esegue il primo percorso del dialogo con PM212IA1. La seconda risposta, gli altri dettagli e la barra originale restano da collaudare.

P7 usa il pacchetto PL con indice a `0x75284`, lo sfondo SATCHEL.PCX, nove oggetti P7_B0–8 e il primo piano MOB_PIC.PCX. B8 è la fotografia. Il ciclo a `0x41cb42` compone gli oggetti a partire da B8, sotto gli altri fogli, con coppie iniziali lette da `0x4974ce–0x4974f6`. La prima tinta di ogni bitmap è il trasparente nella tabella inizializzata a `0x41c95d`. Il controllo degli oggetti sovrapposti passa da `0x41cdf5`. Una selezione della foto imposta il flag passato in AGES a `0x41ce94` e apre MOB_PIC a `0x41cfd7`.

Nel motore, C08B usa il comando 7 a `0x1921` dopo l'animazione del bancone. Il modo 25 usa le scelte di Ernie, verifica che B8 parta coperto, sposta i fogli attraverso il gestore di gioco e conferma che la foto si apra e non compaia più alla riapertura. Il confronto visivo con il runtime originale resta aperto.

Gli eventi del tavolo a `0x3597` e `0x35f2` invocano il comando 8 con argomento 0 o 1. Nel PE, `0x40779c` chiama rispettivamente `0x41d481` e `0x41e26d`. Il pacchetto `P1B/PUZZLE/P8/PUZZLE.PL` contiene 97 risorse con indice a `0xf767c`, inclusi i due sfondi e la tabella P8.TBL. Le 61 posizioni iniziali sono memorizzate come coppie (y, x) a `0x497508`. Gli identificatori delle 30 maschere rosse sono a `0x4976f0`. Le due modalità condividono le posizioni. Nei BBM i dati delle righe sono allineati a due byte anche con larghezze dispari.

La vista normale usa P8.TBL per le ombre dei frammenti. La vista rossa sovrappone le trenta maschere originali. I due gestori restituiscono il controllo all'evento AGES, che ripristina la palette e aggiorna il panorama. Il salvataggio BDSV v2 conserva le posizioni e riconosce i salvataggi v1. Nel PE italiano `0x41d8a3` passa i tasti alla routine `0x41690d`, che riconosce la sequenza `leadhead`. La routine `0x41d8ba` legge le coppie riga e colonna da P8.INI. Il porting applica il preset della sezione START nella vista normale, con le stesse coordinate nella vista rossa. Restano il confronto visivo con l'originale e l'uso dell'indizio nella progressione.

### Album fotografico di C03A

In C03A, il gestore `mug_book` a `0x1aec` seleziona C03Z1A2 se 102 è attivo e C03Z1A altrimenti. La chiamata a `0x1b2b` apre il blocco a `0x1b43`. INIT prepara i flag di pagina 301–308. Il dettaglio usa come prima pagina l'ultimo fotogramma 600×452 della rispettiva clip. ACTIVE attende due secondi a `0x1c19` e richiede JP103VO1.WAV con il comando una tantum `0x1c` a `0x1c1e`. Il primo clic verso destra imposta il flag 102 a `0x1f4e`; le altre pagine utilizzano le risorse C03Z1C–I. Il puntatore e gli indici di pagina seguono i flag e i comandi dello script.

## Arrivo e camminate di C06A

L'INIT di start a `0x13ca` imposta la musica, riproduce CIN106A e W106A, imposta NEXTNODE a (106, 518) a `0x13f8` e trasferisce a N2 (`0x1565`). Le aree N2 a `0x1599` e `0x15ed` impostano CENTERING e NEXTNODE, poi eseguono C06W21 e C06W23A prima dei trasferimenti. NEXTNODE dà 10 verso N1 (`0x141c`) e 12 verso N3 (`0x167d`) come seconda coordinata. Il motore usa il fotogramma corrente per mostrare CENTERING quando la sorgente è video e verifica che il panorama SMK di arrivo sia decodificabile prima di camminare. Gli indirizzi sono offset in C06A.AEX dell'edizione locale. La componente verticale rimane da applicare.

### Ripetizione dei panorami Smacker

Nel gruppo di risorse SMK panoramiche da almeno 1600 pixel di larghezza, 86 file su 88 nell'installazione analizzata impostano il bit 0 all'offset `0x14`. Il decodificatore Smacker di ScummVM include nella durata il fotogramma di raccordo. Il renderer del panorama riavvolge il decodificatore dopo quel fotogramma e preserva l'inquadratura. Il modo 28 verifica due cicli di C06S2A. Rimane il confronto con l'esecuzione originale, incluse le risorse che hanno il bit a zero.

### Cassetta e serratura P15

C16A assegna 118 a `0x110e`. La vista INV18 di INVENTOR.AEX a `0x1af8` presenta la cassetta e assegna 119 a `0x1bd0`. La voce 279 di GAMETEXT.TF contiene `~!112~dresser_lock`. Il segnale della serratura a `0x0d89` invoca il comando 15 con 224 e riprende la condizione successiva dopo il puzzle. Il PE passa da `0x407806` a `0x4205ec`. Le immagini e i tre suoni sono in P15. Le transizioni sono a `0x497aa0` e la sequenza verificata a `0x420945` usa il confronto con la tabella a `0x497a7c`. Con 224 impostato, il dettaglio a `0x0e0e` consente di prendere il dente e assegna 112 a `0x0eac`. La verifica visiva con l'eseguibile originale e il percorso della seconda chiave restano aperti.

Il controllo a `C16A.AEX:0x0dbc` apre il dettaglio del dente solo dopo il completamento di P15. Se il dente è ancora nel cassetto, il porting libera il flag 179 che marca la chiave in uso. All'ingresso elimina anche il flag 179 rimasto nei salvataggi precedenti. Il criterio di disponibilità dell'oggetto originale resta la raccolta del dente, flag 112.

Nel PE italiano il selettore dell'inventario controlla 223 a `0x408abb` per l'oggetto 118 e chiama P14 a `0x408ae2`. P14 legge `INVENTOR/PUZZLE/P14/PUZZLE.PL` da `0x41f33c`, copia le posizioni e le sequenze delle 17 animazioni a `0x497780` e carica 18 hotspot con 17 maschere da `0x49795c`. Le tabelle di salto a `0x41f2ac` e `0x41f2f4` selezionano la manovra e le conseguenti disponibilità. Il trascinamento riporta indietro i pezzi rilasciati prima di metà corsa a `0x41fe05–0x41ff63`. La ruota ha fermi a ±7 e sblocca due meccanismi opposti ai rilasci oltre ±5 (`0x41fbf9–0x41fc91`, `0x42036c–0x4204d2`). La chiusura del puzzle libera lo stato locale.

L'ultimo nottolino assegna 202 a `0x42017c`. Il porting registra anche 223 per ripresentare la vista aperta. INV18 usa l'animazione originale INV18A.TSH e i due hotspot AGES a `0x1bb2` e `0x1c2f` per assegnare 119 e 114 separatamente. Nei salvataggi precedenti in cui gli oggetti sono già acquisiti, i relativi flag restano validi e P14 rimane disponibile se 223 è spento.

### Ceneri di C16A e riapertura del dialogo di C13A

Le assegnazioni CD passano da `0x419150` a `0x403fe9` e consultano DISKGEOG.DEF. Una chiave senza corrispondenza mantiene la sezione corrente. In C16A il filmato di camminata C16W12 usa le opzioni di presentazione del record `0x1b` a `0x0a23`. Il dettaglio delle ceneri usa `0x1c` a `0x1243` per CIN2D1B e annota la voce 322 dopo il dettaglio delle rune. La scelta a `0x1cc1` in C13A richiede CIN2D1B e BS213IB prima di impostare 33. Il modo 32 verifica questa catena e la ripresa della musica dopo CIN2D1B.

Nel PE italiano, `MUSIC=FADE` registra i parametri a `0x4192c6` e `0x4192d4`. Le routine dei filmati li leggono a `0x412231` e `0x41323a` e azzerano la richiesta all'uscita a `0x41274b` e `0x4137f2`. Il chiamante salva i livelli del sottofondo a `0x417627` e li ripristina a `0x417709` quando l'opzione di ripristino è attiva. I record a `C16A:0x1227` e `C19A:0x1702` impostano 25 secondi di attesa e 5 di dissolvenza prima dei filmati. Il porting limita la dissolvenza a quel filmato e conserva la traccia durante la riproduzione.

### C15A e CD2B

L'INIT di C15A controlla DW215ID, DW215IC, DW215IB e i flag 111, 38 e 109 prima del trasferimento a CD2B a `0x158d`. Il menu nel panorama apre il gestore a `0x171f`. Se il menu è vuoto, il ramo a `0x170c` riproduce DW215PC. CD2B imposta il flag 3, cambia le destinazioni della mappa da 31–38 a 39, 40, 41 e 45, quindi trasferisce a C15B a `0x054c`. Il modo 35 verifica il blocco se manca 109 e il trasferimento quando è attivo.

### C18A e il carretto

Il dettaglio a `0x095a` usa il flag 108. Il clic a `0x09dc` riproduce JP218D, assegna 108 a `0x0a05` e disabilita il punto di raccolta. A `0x087d`, il ramo senza oggetto esegue JP218C. Il ramo con l'oggetto esegue JP218E, azzera 108 e trasferisce a `c19A`. Il modo 37 percorre i due rami. Nelle viste di dettaglio il motore dà precedenza al rettangolo più piccolo quando copre la stessa posizione di un'uscita più ampia.

L'hotspot del sopraluce `0x087d` ha il rettangolo sorgente `[1796, 2073) × [0, 96)`. Il ramo di successo consuma 108 a `0x08d4` prima del trasferimento a `0x08e2`. Per scegliere il gestore, il motore usa un solo esito di valutazione su copie dei flag. Eseguire di nuovo l'evento su quelle stesse copie selezionava il ramo con 108 già azzerato.

### Visite al vaso in C19A

Il gestore a `0x1245` apre vase_mid, vase e vase_stuff. La prima visita imposta 110 e 37 a `0x1575` e `0x1591`. La seconda chiama CIN219B a `0x1541`, imposta 315 e riprende il chiamante fino al trasferimento in N2 a `0x129f`. La terza acquisisce la foto con 111 a `0x14f8`. Il modo 38 percorre le tre visite e verifica che la foto si aggiunga soltanto nell'ultima.

### Armadio e invito di C19A

La voce 274 di GAMETEXT.TF contiene `~~armoir_handle`. INVENTOR.AEX assegna il sigillo con il flag 114. La vista del manico invia il segnale `use_inventory`, verifica il sigillo e imposta 174. La chiamata riprende nell'armadio, apre `armoir_inside` e conduce all'invito `armoir_mid1_2`, che assegna 109 nella sua inizializzazione. Il modo 39 verifica il percorso e i due lati dell'invito.

### Fiammifero e telefono di C17A

L'INIT di INV21 imposta il flag 35. Aprire il fiammifero riproduce INV21B1, richiuderlo consente di girarlo. C17A usa il comando 16. La sequenza numerica si trova a `0x49748c` nel PE locale. Le azioni dei tasti usano filmati a schermo intero, con risposta diversa per un numero errato. La chiamata corretta dopo HC217IA esegue CIN217B, poi il chiamante imposta 36 e trasferisce in C18A. Nel file locale HC217A.SSK il primo pacchetto misura `0x6e2e` byte, mentre la dimensione Smacker standard riserva due bit bassi per i flag. La somma dichiarata dei pacchetti successivi corrisponde al file solo conservando quei due byte. Il motore ricostruisce un flusso allineato in memoria e il modo 36 verifica la riproduzione.

### Cassaforte P11 e fascicolo di Pensky

C15B invoca il comando 11 con il flag 222 a `0x16f9`. Il PE passa da `0x4077fc` a `0x41eb00`. Il controllo della combinazione a `0x41f13e` confronta tre posizioni a base zero con la tabella a `0x497768`. Il ramo centrale accetta esattamente un passaggio sul primo numero e l'ultimo ramo rifiuta un nuovo passaggio sul secondo numero. I rettangoli sono definiti a `0x41ec9f`, `0x41ecdd` e `0x41ed1b`. Il quadrante Smacker di 60 fotogrammi combacia con lo sfondo PCX all'origine dello schermo (466, 173), con sfondo a (15, 20). Il ramo a `0x1714` apre `safe_open` e impedisce l'uscita ordinaria finché la sesta pagina del fascicolo non viene mostrata. Al ritorno prosegue con DW215B, assegna 42 e 120, aggiunge la nota 320 e passa a C12B attraverso `0x114e`.

### Colloqui di ritorno prima di CD2B

C13A apre BS213ID a `0x1d29` dopo CIN219B. La scelta a `0x1d51` richiede la foto (111) e BS213ID, avvia BS213IE e assegna 38. C15A offre DW215IB a `0x1651` dopo HC217IB, DW215IC a `0x1687` dopo CIN219B e DW215ID a `0x16af` dopo BS213IB1. Il modo 41 esegue questi rami e verifica l'ingresso di CD2B dopo l'aggiunta dell'invito.

### Colloqui e invito in CD2B

C21B esegue JP221A alla prima visita e CIN221A con W221A al ritorno. Il colloquio a `0x1fdd` emette MUSIC=FADE prima di WP221IB. Il PE a `0x412231` e `0x41224b` converte i due argomenti da secondi a millisecondi. C26B riceve il segnale `use_inventory` a `0x1682`. La voce 269 di GAMETEXT.TF lega l'invito (109) alla vista C26N1. Lo script riproduce JM226IC1, consuma 109 e assegna 116. Il colloquio C21B a `0x2027` riproduce WP221IC1 e assegna 44 per C24B.

### Sigillo P22 e accesso a C22B

C24B chiama il comando 22 con il flag 227 a `0x0c0e`. Il PE passa da `0x407840` a `0x4218ac`. La tabella a `0x497cc0` inizializza le colonne. I cinque controlli usano le maschere P22_HS0–4. A `0x4221e4` il trascinamento viene quantizzato in passi di 20 pixel e i rami a `0x422348` richiedono due passi. `0x422399` e `0x422427` ruotano la parte anteriore e l'ordine delle colonne. `0x4224b1` e `0x422581` inseriscono e rimuovono uno spazio davanti alla colonna. Il confronto a `0x422a40` accetta l'ordine 10–13 a partire da qualsiasi colonna. Il disegno usa i PBM di PUZZLE.PL, le cui righe sono allineate a due byte. C24B verifica insieme 227 e 116 a `0x0a91`, aggiorna la mappa e trasferisce in C22B.

### Piuma e trasferimento CD2C

C12B chiude l'accesso alla piuma in `book3` a `0x0afb` quando 113 è già impostato oppure WP221ID manca. `raven_feather` assegna 113 a `0x0bf3`. C22B trasferisce a CD2C a `0x04d5` con 112 e 113. CD2C imposta 4 e azzera 39–45 prima di C22C. Nella variante locale C22MUSIC.SMK si trova in BDAHLIA/SOUND.

### Attese ACTIVE negli esterni

C26A/C26N0 ha un ACTIVE a `0x058b`. Il record `0x30` a `0x05a4` ha argomento 50 e precede VO226B. C22B/C22N0 ha un ACTIVE a `0x0536` con argomento 20 a `0x053f`, seguito da VO222C. Le attese sono in decimi di secondo. Il runtime riprende il gestore alla scadenza e aggiorna il flag di scena al momento della riproduzione.

### Apparecchio e illuminazione del museo

C22C/N2 ha un evento ACTIVE di mezzo secondo con sovrapposizione BBM e oggetto 124. C22C/N3 consuma il disco tramite USEITEM, imposta 304 e apre il percorso degli occhiali. L'inventario conserva i flag di ingresso del nodo durante la selezione degli oggetti.

`P2C/PUZZLE/P20/PUZZLE.PL` appartiene all'apparecchio di ascolto di C22C. Decodificando i PBM con le rispettive palette, B0, B1, B3, B6 e B7 corrispondono nell'ordine a C22Z1A, C22Z1B, C22Z1C, C22Z1D e C22Z1E. Ciascuna coppia ha le stesse dimensioni e correlazione di luminosità superiore a 0,9976. I file sciolti usati dallo script hanno palette e pixel leggermente diversi. Nel pacchetto si vedono anche il vassoio e il disco come grafica separata.

Il segnale d'inventario a `0x0ff0` in C22C/C22N3 imposta 304, azzera 124, compone C22Z1C.BBM a `0x1024` e riproduce P20_PLT1.WAV a `0x1042`. I gestori `turntable` e `hset_glasses` a `0x0e42` e `0x0ef7` selezionano le viste e le sovrapposizioni. Con 304 attivo, `glasses` a `0x0d51` entra nel ramo JP222C. Il PE italiano con SHA-256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43` cerca i comandi nella tabella a `0x4075d8` tramite `0x407745`. Il valore 20 è assente e raggiungerebbe l'uscita predefinita a `0x407c9c`. La scena distribuita usa direttamente AGES e i BBM sciolti.

Nel PE Windows della variante documentata, i comandi AGES 102, 103, 104 e 106 passano rispettivamente da `0x407ab8` a `0x40da78`, `0x407aeb` a `0x40dae4`, `0x407afb` a `0x40db10` e `0x407b57` a `0x40dc30`. C23C usa la tabella C23.LTB di 32 livelli e maschere FLITE da 92×92. Il livello 31 è l'ambiente. Il modo 48 verifica l'installazione delle sei maschere e il trasferimento. La cadenza corrente di 65 ms è provvisoria.

### Mappe di CD3

Le varianti 5 e 6 sono a `0x496ce8` e `0x496e5c`. Caricano WMAP3A/B.PCX da 600×452, poi WMAP3.SMK da 140×160. Il filmato è composto sulle coordinate (460, 0) relative all'immagine a 10 fotogrammi al secondo. A `0x41b543` il tipo 2 evita di caricare la LTB. La variante 5 abilita le foto con 49–55 e la 6 con 56–59. Il ramo di WMAP6 a `0x042f` azzera HELP prima del ritorno. Il motore riconosce l'istruzione del gestore della mappa. La finestra originale di aiuto contestuale resta da implementare.

Il comando 100 a `0x41ae41` dà precedenza a 256, poi a 257. Imposta rispettivamente C30A o C30B con nome di ingresso exit_dreams. Il modo 50 verifica la selezione di quel nome e il gestore WMAP prima del trasferimento. La riproduzione dei sogni e il ritorno completo a C30 restano da collaudare.

### Cassetti P21 e cartolina CD3A

C23C/N2 chiama il comando 21 a `0x0f90` per il flag 115. Nel PE Windows il dispatcher `0x40781c` chiama `0x420ab0`. L'ordine nell'array `0x497ae8` viene confrontato a `0x4216ef`. La chiusura azzera l'ordine a `0x421719`. L'array `0x497b40` contiene le coordinate delle quattro viste. Il primo accesso al cassetto 10 riproduce JP223B e imposta 360.

Nel PE italiano con SHA256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`, P21 inoltra la scorciatoia configurata al selettore a `0x421157` e la richiesta della barra al dispatcher a `0x421176`, con maschera `0x1a`. La voce Inventario passa da `0x415e95` al selettore originale. Dopo la chiamata P21 riprende a `0x42117b` mantenendo la faccia e l'ordine locali. Il porting richiama lo stesso inventario usato nei dettagli e conserva anche la vista ravvicinata.

CD3A riproduce CIN328A, sostituisce la pagina con C28Z1 a `0x0900` e attende un secondo prima di VO328B. Il blocco nominato start contiene direttamente l'area cliccabile a `0x0956`. La scelta imposta il flag 136, riproduce CIN328A2 e passa a C30A. Nell'edizione locale il filmato CIN328A2 è in formato SSK.

### Colloqui e libro all'inizio di CD3A

In C30A la scelta a `0x265d` richiede CIN3D2B già visto e apre il blocco c30book a `0x2903`. Le due pagine originali C30Z1A e C30Z1B e i puntatori dipendono da 301 e 302. Ripreso il dialogo, l'istruzione a `0x26dc` registra la voce 334 nel taccuino. Il modo 51 predispone CIN3D2B e verifica la selezione con il puntatore, le due pagine e il ritorno al colloquio.

In C29A il punto interattivo di Sullivan a `0x1619` chiama il menu di argomenti. La scelta a `0x157a` assegna il flag 51 per la mappa, mentre `0x15b4` riproduce BS329IB su Von Hess. Gli argomenti sono selezionati in due aperture consecutive del menu.

### Scorrimento verticale nei panorami

Nel PE Windows della variante documentata, la routine a `0x4181fd` crea la finestra 600×300 con origine (20, 90). La trasformazione del movimento del mouse a `0x40bbaf` e `0x40bbc1` aggiorna entrambe le coordinate. La prima chiama `0x40d71c` e limita la riga iniziale tra zero e l'altezza della sorgente meno l'altezza della finestra. I due limiti sono inizializzati da `0x40d4e1` a `0x40d4f3`. La seconda chiama `0x40d7c4` e riavvolge la colonna del panorama circolare. Le direzioni del movimento scelgono le risorse 15–22 tra `0x40bbe2` e `0x40bc3e`.

In ScummVM il trascinamento muove la camera su entrambi gli assi. Le frecce verticali offrono lo stesso accesso alle righe della sorgente. Il clic, il cursore AGES, la composizione e il salvataggio usano la riga effettiva della camera. Rimangono da confrontare la velocità del mouse e le varianti di controllo dell'originale.

### Fascicolo di Winslow in C31A

Il colloquio a `0x2352` offre a `0x214c` il primo fascicolo. Il blocco `0x23d4` contiene 19 schede e il tasto di chiusura. Ciascuna scheda torna all'indice tramite il blocco nominato show_casefile a `0x27e8`, che sceglie C31Z0A o C31Z0B secondo DW332IC1. L'ultima scheda a `0x33ac` riproduce PM331IF al primo accesso e l'evento a `0x27ce` può disattivarla fino al ritorno da C32A. Il primo colloquio registra 332. La scelta su Von Hess a `0x2242` riproduce PM331IB, imposta 127 e 55 e registra 335. Il modo 54 verifica l'uso del fascicolo e il passaggio dalla scelta di dialogo alla destinazione C40 sulla mappa.

### Porta P27

Il comando 27 a `0x40784a` chiama `0x422d40`. Le 16 sedi e i dieci indici grafici provengono dal pacchetto P27. Le tabelle `0x497e70`, `0x497eb0` e `0x497ef0` contengono la disposizione iniziale, il bersaglio e le coordinate. Il valore 99 rappresenta la sede vuota dopo aver sollevato un pezzo. Posare un pezzo in una sede piena lo scambia con quello che occupava la sede. A `0x4235f2` ogni posizione viene confrontata con il bersaglio e a `0x423604` tutte le posizioni devono coincidere. I salvataggi ScummVM versione 4 conservano la disposizione completa.

Nel PE italiano il ramo a `0x42348f` carica `P27_M%d*.PCX` per il simbolo sollevato. Il caricatore ordina i nomi a `0x44cd84` con il comparatore `0x44cd20`. A `0x4234da` imposta il punto di aggancio al centro e la frequenza a 15 Hz. A `0x4234ea` assegna l'indice trasparente 4 alle immagini. Il pacchetto contiene 30 fotogrammi distinti di 72×72 per ciascuno dei dieci simboli. La palette della porta coincide con quella dei fotogrammi per tutti gli indici visibili. Il modo 55 verifica il ciclo intero, il ritorno al puntatore dopo il rilascio, gli scambi e la soluzione.

P27SPIN dura 3,17 secondi e contiene quattro passaggi udibili. Nel PE italiano il clic a `0x4232e9` arresta P27SPIN e a `0x4232f5` avvia P27PULL, un singolo suono di 0,82 secondi. Dopo cinque aggiornamenti da 100 ms il ramo a `0x423485` avvia P27SPIN solo se resta un pezzo in mano. Il ramo di posa a `0x42358e` lascia la traccia di rotazione ferma. Il modo 55 verifica l'avvio ritardato della rotazione e il suo arresto al rilascio mentre P27PULL resta attivo.

Il comando 29 di C33A riceve l'indice dell'imposta (1–9) e il flag 229. Nel PE italiano con SHA256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`, la chiamata a `0x407878` entra in `0x423750`. Le tabelle `0x497f70` e `0x497fb8` posizionano la maschera BBM e i fotogrammi Smacker. Le tabelle `0x498000` e `0x498090` definiscono i due margini di uscita. I gestori `0x423ab7` e `0x423b5f` convertono il trascinamento orizzontale in passi di dieci pixel. `0x423bc5` accetta la nona imposta al fotogramma nativo 16, `0x423c24` scandisce la chiusura a un passo ogni 50 ms, e `0x423cbb` assegna il flag. Le risorse delle nove viste sono lette da P3A/PUZZLE/P29/PUZZLE.PL. I modi 142 e 143 collaudano le risorse e i rilasci col mouse. Resta da verificare la sequenza con le luci e il battiscopa durante la partita.

### Torre C40 e pulsanti P35

Il comando 35 a `0x4078cd` chiama `0x426078`. Nel PE italiano (SHA-256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`), la tabella a `0x498318` dà le sei posizioni. Il codice a `0x4261ca` registra i controlli 1000–1005 con il cursore 9. A `0x426387` legge il risultato del controllo e a `0x4263ad` lo confronta con la sequenza a `0x4982f8`. La chiamata a `0x4263d5` imposta il flag. In C40 l'evento secondario a `0x0681` delega interamente all'evento principale tramite `0x2b`. Il flag 232 trasferisce a C41A o C41B secondo il capitolo.

Il motore mostra P35_BG in riposo e usa le maschere P35_B0–5 per rilevare il pannello sotto il cursore e disegnarlo premuto quando si tiene premuto il tasto sinistro sopra quel pannello. Il rilascio sullo stesso pannello registra un solo passo. Il modo 56 prova il ramo C41A, il ritorno alla mappa dalla torre e l'azzeramento dopo un errore. Il modo 202 con `--tower-panels` verifica il passaggio del puntatore, i sei pannelli premuti singolarmente, l'annullamento trascinando fuori e la soluzione col mouse.

### Museo C41A

I panorami N1, N2 e N3 si trovano a `0x08f4`, `0x0ac3` e `0x0c7c` in C41A.AEX. Gli undici dettagli statici hanno due eventi e usano la coppia `0x22` e `0x2d` prima di mostrare la pagina con `0x1b` o chiuderla con `0x2f`. Lo stesso dettaglio può essere raggiunto da più aree o panorami. Il modo 58 collauda tutte le risorse distinte e tre trasferimenti.

### D02A e D03A

L'ingresso senza nome di D02A usa il primo blocco nominato, d02. L'evento della porta è a `0x09d6` e sospende l'interpretazione al comando 27 a `0x09fe`. L'esito del puzzle abilita CIN3D2B e l'ingresso D03MNSAT. L'evento di tastiera di tipo `0x0a` usa il codice 27 per Esc. Il comando 111 a `0x407c6a` chiama `0x413f69`. I profili audio a `0x496570` alimentano l'interpolazione dell'intensità del ciclo sdoor_m2 secondo l'orientamento della camera.

Il portale raffigurato in D02S1 usa l'evento `0x0a91` e apre D02S2 a `0x0b12`. Nel PE italiano il comando 107 entra a `0x407b67`, riconosce l'estensione SMK e chiama `0x40db84` per installare D02LITE.SMK. La risorsa contiene 60 maschere 300×152 a 10 Hz e un fotogramma di raccordo. Il comando 102 a `0x091e` carica la tabella D02.LTB. A `0x40d678` l'originale limita l'origine della maschera al riquadro della scena in base alle sue dimensioni raddoppiate. A `0x40c09c` passa l'immagine proiettata a `0x407210`, che applica un livello della tabella a ciascun blocco 2×2. La parte visibile copre 600×300 pixel. `tools/inspect-panorama-projection.py PE --dream-data GAME_DATA` ripete il confronto al pixel per i fotogrammi 0, 19 e 59.

Il passaggio conserva le inquadrature NEXTNODE e usa le regioni originali per D02S2–D02S5. L'evento `0x0b97` torna a D02S1 e il comando 106 libera la luce. I cicli vocali ripartono all'ingresso di ciascuna vista e il volume segue l'orientamento. La curva delle voci resta da confrontare con il gioco Windows.

I filmati interattivi D03A sono blocchi di tipo 1. I fotogrammi originali 600×452 sono centrati a (20, 14), mentre le regioni del mouse restano riferite a (20, 90), con coordinate y negative per alcune aree in alto. Il modo 57 prova il collegamento a Saturno da `0x09fb` e la regione di uscita a `0x116e`. Il percorso di uscita a `0x2b59` azzera il flag 256 prima di rientrare da Cassandra.

Il passaggio corretto tra i pianeti conserva il flag 301 inizializzato da d03. Giove usa quel flag a `0x0cd9` per raggiungere la Terra con il punto nascosto a `0x1659`. Il punto esegue il blocco nominato d03thule a `0x1688`, riproduce CIN3D3A e apre D04A. La prova 60 percorre le aree AGES con il flag impostato dall'entrata dello script.

### Visioni della vasca in D04

N2 avvia D04WATER tramite `0x25` nell'evento ACTIVE di D04A a `0x0817` e di D04B a `0x0b1b`. Il PE passa da `0x41a3fc` a `0x414200` prima di aggiornare le componenti spaziali a `0x41408c`. Il campione resta attivo nei due panorami e nella vasca. Gli opcode `0x28` portano il livello da 10 a 20 sulla riva e a 30 nella vasca. L'attenuazione delle due componenti in funzione della camera resta da implementare.

In D04A il gestore a `0x08c5` apre la vasca. Le sette regioni mostrano le visioni delle singole figure e i relativi filmati di ritorno. Il flag 328 viene impostato dalla visione. La fascia superiore torna a N1 e l'evento Esc a `0x0902` conduce a Cassandra. D04B usa il flag 131 a `0x0bf7` per scegliere la seconda vista della vasca. L'evento a `0x104c` riproduce DE3D4B e passa a C30B/exit_dreams. Il ramo a `0x0caf` riproduce le scene di Cassandra e apre C41B/N4. La scelta di Cassandra a `0x0b72` entra in D04B con il flag 257. Il modo 61 copre questi due percorsi.

Il passaggio `0x1093` di D04B trasferisce il controllo dopo DE3D4B. I filmati del risveglio iniziano prima che sia pronta la nuova vista. Il motore arresta D04WATER all'ingresso di `exit_dreams` in C30A e C30B, prima di W330C e CIN330B1. I cambi di inquadratura all'interno di D04 conservano il loop della vasca.

### Candelabri C41B e P36

C41B/N2 a `0x1812` rende disponibile il dettaglio dei candelabri dopo CIN339B2. Il suo comando 36 a `0x2005` sospende INIT finché P36 consegna il flag 233. Il ramo di successo riproduce JP341A, apre la pagina C41Z14 e consente di prendere l'oggetto 131. Il ramo di rinuncia chiude il dettaglio P36 e torna ai candelabri.

C41B usa DE3D4B all'ingresso per selezionare N4 a `0x1c8e`. Il colloquio a `0x1cf0` disabilita entrambi gli hotspot del personaggio. In N5 l'evento ACTIVE a `0x1d8c` verifica PM341PA e lo riproduce dopo 100 decimi di secondo. La selezione a `0x1e65` riproduce JP341B e CIN342A e passa a CD4. Il modo 62 verifica l'attesa, le transizioni e l'ingresso in E02.

Il comando 36 a `0x4078e3` chiama `0x426460`. Le tabelle a `0x49835c`, `0x4983ac` e `0x4983d4` definiscono le dieci maschere del mouse, le posizioni dei cinque filmati e le posizioni degli indicatori. Il gioco legge le variazioni per le cinque parti da P36.INI, le somma o sottrae a seconda del verso e limita gli indicatori a 0–2. Il confronto con i cinque valori di `0x498348` avviene a `0x426c62`. Il modo 59 verifica entrambe le direzioni di rotazione e il ramo positivo dello script.

Le tre tabelle registrano le coppie in ordine Y, X. Il PE aggiunge (20, 15) in `0x426797–0x4267b3` per gli Smacker, in `0x426863–0x42687d` per le maschere e in `0x426bfa–0x426c1b` per gli indicatori. In `0x4268b3–0x4268ce` assegna il cursore 2 ai primi cinque controlli e il 4 agli altri. L'apertura a `0x426671` presenta P36_BG.PCX. Il disegno degli indicatori a `0x426c27` segue la rotazione. Il modo 205 confronta il fondo originale, esercita entrambi i versi col mouse e verifica il flag 233.

### Sbarre della prima porta di E03

Il comando 39 di E03 a `0x0b75` arriva alla routine P39 `0x427a4c` dal dispatch a `0x40790f`. I fotogrammi di P39_HS.SMK descrivono l'area della leva e P39_SMK.SMK ne descrive la resa. Il centro corrisponde al fotogramma 90. I tratti fra gli incroci sono costruiti a `0x427fc3` e gli incroci sono nelle tabelle `0x4984a8` e `0x4985a8`.

La routine a `0x4283de` riconosce le dieci posizioni di arresto. Mantiene le ultime quattro posizioni distinte e a `0x428468` confronta la sequenza con le regole di apertura o chiusura di P39_INI.INI. Lo zero nelle regole accetta qualunque posizione. Dopo l'apertura delle otto sbarre, `0x4287bd` imposta il flag ricevuto, 235 in E03. La prova 64 copre la prima porta.

### Chiavi della seconda porta di E03

Il comando 40 a `0x0d66` invoca P40 tramite il dispatch a `0x407925` e la routine `0x42888c`. P40.INI contiene sia le chiavi che si possono girare in ogni serratura sia la combinazione vincente. Il PE controlla le posizioni girate e il valore di ciascuna chiave a `0x42971c`, poi imposta 236 a `0x429751`. Le coordinate a `0x4985e8`, `0x4987e8` e `0x4989e8` distinguono chiavi sul supporto, inserite e girate.

Il PE distingue i controlli 1008–1015 per girare e 1016–1023 per estrarre. Dopo l'inserimento, `0x42943b–0x429498` abilita la zona da 31×23 sulla testa della chiave, con le coordinate da `0x498c08`. Il ramo `0x429050–0x42907a` accetta la presa soltanto a chiave dritta. Girare la chiave disabilita la presa e usa il cursore 1 a `0x429627`. Raddrizzarla riattiva la presa e ripristina il cursore 2 a `0x4296de`. In ScummVM un clic sulla testa prende la chiave e un clic successivo la ripone. Il trascinamento resta disponibile.

Le chiamate di tipo 5 possono anche riprodurre WAV. E03 a `0x0cab` chiama VO403B durante il dettaglio, lasciando a schermo il fotogramma di E03_Z1. Il modo 65 verifica la ripresa del gestore dopo il comando, la battuta e il ritorno dalla pagina del tesoro.

### Leve della terza porta di E03

Il comando 41 a `0x0f7d` invoca P41 tramite il dispatch a `0x40793b` e la routine `0x429828`. P41.INI fornisce i pesi delle sette leve e la somma obiettivo. La routine a `0x429f0b` calcola la somma in funzione delle posizioni. Con esito corretto la tabella a `0x498de0` definisce gli otto segmenti del filmato. Ogni tentativo errato riproduce un breve avanzamento seguito dal ritorno del braccio. L'ottavo segmento corretto arriva al fotogramma 205 e `0x429ffc` imposta 237. La prova 66 copre entrambi gli esiti e la ripresa della porta fino al tesoro.

Nell'edizione italiana, il dettaglio `dahlia_treasure` di E03 conserva l'ultimo fotogramma di E03_Z3.SMK fino al clic sul tesoro. L'evento a `0x11d9` riproduce CIN403A.SSK e SR402A.SSK con due comandi `0x10` a `0x11f2` e `0x1205`. Il comando `0x23` a `0x1218` trasferisce il controllo a E05.AEX. Il gestore dei dettagli lascia a schermo il fotogramma del filmato durante il passaggio. Il modo 66 confronta lo schermo indicizzato con il primo piano conservato prima che E05 disegni la nuova scena.

### Argano di E05

Nel PE Windows con SHA256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`, il comando 42 a `0x0f97` di E05 invoca P42 dal dispatch a `0x407951` verso `0x42a498`. A `0x42a539`, `0x42a553` e `0x42a56f` legge il flag di base e i due successivi. La tabella a `0x498e00` contiene le quattro posizioni delle maschere. Gli hotspot 0 e 3 impostano rispettivamente 239 e 240. Gli hotspot 2 e 1 li azzerano. Quando i due sono attivi, `0x42acec` imposta 241 e `0x42ad03` richiama P42ROPE.TSH. L'uscita registra i tre valori a `0x42adba`, `0x42add1` e `0x42adea`. Gli asset sono in P4A/PUZZLE/P42 e sono letti sul posto. L'evento del tesoro a `0x11d9` contiene il trasferimento verso E05.

### Orbite di E02 e tabella del quarto disco

Nel PE Windows con SHA256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`, `0x407745` cerca il comando nelle parole a `0x4075d8` e `0x407748` indicizza i puntatori a `0x40763a` con il numero di iterazioni rimanenti. I comandi 38, 39, 40, 41 e 42 corrispondono rispettivamente a P38, P39, P40, P41 e P42.

E02 esegue il comando 38 a `0x1707`. Il dispatch a `0x4078f9` chiama P38 a `0x426d84`. P38.INI fornisce angolo di base, angolo iniziale, raggio e accoppiamento di ciascuna orbita. A `0x4278c2` il motore presenta i pianeti dopo la rotazione. Vengono usate otto immagini per orbita, una per banda di 45 gradi rispetto alla base. La verifica a `0x4279a6` abilita la soluzione quando tutti i pianeti sono nella prima banda. Premendo il Sole, `0x427556` imposta 234 e il gestore prosegue con CIN402A. La prova 63 verifica un tentativo iniziale fallito, l'allineamento e il trasferimento a E03.

### Indizio dell'argano in E05

L'ACTIVE di E05/N3 a `0x0dc3` richiama 43 quando VO405F non è ancora stato eseguito. Il dispatch a `0x407967` installa il controllo a `0x42ae18`. I campi `+0x394` e `+0x398`, valorizzati da `0x40d947–0x40d9fc`, sono la riga e la colonna del puntatore nella proiezione. Il callback richiede `240 < y < 375` e `1210 < x < 1320` per più di 500 ms e poi invia `found_winch`. Il gestore a `0x0ebd` riproduce VO405F. La prova 68 verifica anche l'azzeramento dell'attesa quando il puntatore esce dall'area.

Il gestore imposta il flag 242 a `0x0ed7`. Fino ad allora l'INIT di N1 e N1B usa `0x11` a `0x09c4` e `0x0ae8` per disabilitare l'evento di indice 2, la camminata verso N4. La lista dei collegamenti segue lo stato calcolato dall'INIT. In N4, l'evento a `0x0f01` seleziona E05W41 e N1 oppure E05W41B e N1B in base al flag 241. Il ritorno dal puzzle ricalcola il collegamento usando l'esito appena registrato.

### Fuga da E05 e torcia della cripta

A `0x0ba3` di E05/N1B il ramo con 239 e 240 attivi riproduce CIN405C ed E05LOSE, disabilita il salvataggio all'uscita e invoca 999. Il PE a `0x407c97` restituisce -4. Con 239 attivo e 240 spento si riproduce CIN405E, si disabilita la torcia e si trasferisce a E07.

In E07 il trasferimento `0x3e0f` raggiunge il blocco nominato `start2` a `0x3e25`. Il suo ACTIVE prepara la prima vista. Il comando 105 a `0x3e52` usa il dispatcher `0x407b29` e la routine `0x40db84` per TORCH.SMK. Il comando 31 a `0x3e5d` installa la bussola tramite `0x407882` e `0x423d24`. A `0x423eb3–0x423ef0` il PE italiano calcola l'angolo dalla differenza tra la colonna corrente, già avvolta, e quella iniziale. Scala la differenza di 360 gradi sulla larghezza del panorama, aggiunge il terzo operando di NEXTNODE e riduce il risultato modulo 360. C35B ed E07 usano la colonna e l'angolo d'ingresso della vista, inclusi quelli ripristinati da salvataggio.

Il comando 104 usa `0x407afb` e `0x40db10` per FLITE0–5.BBM, con il bit `0x40`. La torcia Smacker usa il bit `0x80`. Entrambi i bit portano alla stessa composizione a `0x40c08c–0x40c0c9`, che invoca `0x407210` e raddoppia ogni pixel della maschera per asse. Lo stesso controllo dei due bit a `0x40d664–0x40d6ec` limita la posizione ai bordi del panorama. Il fascio della torcia elettrica di E05 e C23C misura 184×184 pixel a partire dalle maschere 92×92. In E07 la maschera 300×152 è raddoppiata e ritagliata all'area visibile. `tools/inspect-panorama-projection.py PE --flashlight-data GAME_DATA` confronta il compositore del PE con FLITE0, FLITE2 e FLITE5 al centro e ai due angoli.

`COMPASS.BBM` è un PBM ByteRun1 di 89×89 pixel. La decodifica rimuove un byte di riempimento per riga dall'immagine espansa di passo 90. Nel PE italiano `0x423dc8` imposta il perno di rotazione (45,45), `0x4248fe` ruota i vertici in senso antiorario a gradi crescenti e `0x423e46–0x423e6d` ricava la posizione del riquadro (551,391). Il motore mantiene la palette della scena e rimappa i colori della bussola. Il modo 204 confronta il riquadro e le quattro direzioni cardinali con i pixel di riferimento estratti dalla risorsa originale. Resta da confrontare il ricampionamento a gradazioni intermedie con il rasterizzatore originale in esecuzione.

In E07/N1, il comando `SHOW=0` a `0x3eb3` precede le due clip di camminata e il passaggio da E06S1.PCX a N2. Il censimento di E07.AEX trova la stessa assegnazione in tutte le 126 camminate lineari fra panorami. Il risolutore dei collegamenti accetta `SHOW` con valori immediati 0 e 1, già interpretati dal runtime, e mantiene le aree di queste camminate cliccabili.

Il modo 71 usa gli eventi del mouse per il percorso E07/N1 → N2 → N17 → N18 → N6 → N19 e verifica il ripristino della bussola. L'uscita a `0x59e3` di N19 spegne la torcia e passa a `from_d3` in E11. L'ACTIVE a `0x0b2a` chiama `reset_doors`, poi assegna la porta e trasferisce a `start`. Il campione TORCH prosegue col volume richiesto dallo script.

### Cilindri del tempio E11

In E11/N2 i record `0x12bf`, `0x12f4`, `0x1329` e `0x135e` eseguono il comando 44 per le facce 0, 2, 3 e 1, con flag di uscita 243. Il dispatch a `0x407976` invoca `0x42aea0`. La tabella a `0x498e20` contiene le posizioni iniziali, quella a `0x498e60` le posizioni vincenti e quella a `0x498ea0` le coordinate delle strisce. Il trascinamento supera la soglia di 20 pixel a `0x42b44d` e scorre i 48 fotogrammi. Il confronto delle quattro facce comincia a `0x42b57f`. Il blocco `solve_p44` verifica 243 prima del trasferimento a E13. Il modo 72 verifica il puzzle e il flag, mentre il modo 73 verifica gli hotspot, il ripristino e l’arrivo a E13. Resta il confronto visivo con il gioco originale.

### Sacco di rune e cripta dell’abate

In INVENTOR il dettaglio INV4 rappresenta il sacco di rune. Il PE Windows chiama P2 a `0x408c59` con il risultato 220 passato in ECX da `0x408c45`. La verifica a `0x437d85` richiede tutti i 24 pezzi e confronta le tre file in ordine inverso e con la stessa rotazione ciclica. A `0x4380a5` scrive il risultato al termine dell’interazione. Il layout iniziale è in `RUNES.DAT`. La routine `0x44c594` carica le texture MCG e `0x44c420` decodifica i nibble a differenza di indice, con 14 per le ripetizioni e 15 per gli indici assoluti. Il porting usa le geometrie GS per la resa tridimensionale e la selezione delle facce.

L'oggetto 127 usa il testo 227 di `GAMETEXT.TF` («Invitato» nella variante italiana). Il blocco INV27 di INVENTOR.AEX è privo di risorse. A `0x408af6` l'eseguibile italiano confronta l'indice con `0x1b` e a `0x408b0b` chiama `0x43dd59`, che crea il contesto e passa al gestore `0x43d7a9`. Il gestore configura una vista di 500×450, usa quattro unità angolari per pixel nel trascinamento, abilita U a `0x43da5a` e il ripristino a `0x43da32`. L'indice 428 seleziona la guida italiana al foglio. La selezione delle pieghe inizia a `0x439e99` e il cursore viene aggiornato da `0x43a7ce`. Il ramo da `0x43c59f` applica la piega. Evidenze REA `ev_a4b5dc5d02cf73df76977c5a0d9ab454a96d746d199abebdc35552cd5913e4aa` e `ev_b677c8fb996e55932925e2dbcb506003d967ade1fbd61e8dc8c8356b89e80b77`.

`FOLDING.PL` contiene GAMEPAL.RTP con componenti a sei bit, le facce ORG_PUZ1.MCG e ORG_PUZ2.MCG da 512×512 e FOLDING.GS (PHSG versione −4, 32 triangoli con due facce). La variante MCG 6 legge l'estensione GCMS a `0x44c5dd` per ricavare la lunghezza compressa a 32 bit. Il porting rappresenta le pieghe come riflessioni sulla griglia del modello e inverte la pila del lembo. Il rilascio del mouse e il disegno condividono la geometria proiettata. I salvataggi v16 registrano angoli e pieghe. Il risultato è un indizio grafico per la porta e l'inventario conserva l'oggetto.

Il PE italiano cerca da `0x43d365` una piega precedente lungo il bordo selezionato. Confronta la maschera delle parti piegate con tre maschere di ciascuna azione successiva. Se la verifica passa, sposta la piega in coda e richiama l'annullamento `0x43d1d5`. Il porting ripete le altre pieghe, verifica che i lembi mobili siano indipendenti e confronta geometria e ordine delle pile prima di aprire il lembo selezionato. Il puntatore e il clic usano gli stessi segmenti visibili. Evidenza REA `ev_fbfe09eb0a40a2046877b32cd874aecd3295d761046b3fd1556227cb33e2d909`.

Nella variante italiana il disegno dei contorni a `0x46eb66` e `0x46ebbf` legge `0x4a36b4`. È la voce 8 della tabella RGB444 di BG.RTP, dopo i 768 byte di palette. Il valore 229 disegna il reticolo scuro sul telo. I triangoli di GEM.GS conservano la profondità necessaria per individuare gli alloggiamenti, mentre il cappuccio e i frammenti hanno superfici opache. La [schermata originale](https://questzone.ru/showpic.php?solutions/pics/dahliaj_31.jpg) mostra il telo visibile attraverso il reticolo.

La routine nativa usa gli assi della mappatura GS e avvolge gli offset alle dimensioni della texture (`0x46d853–0x46d8d4`). Nel porting le facce decorate condividono la proiezione calcolata dagli assi della prima faccia e dall'estensione di tutte le facce decorate del frammento. Questo evita il salto di fase fra triangoli. In tutte le otto texture BOT da 128×64 il simbolo è presente in entrambe le metà, e una sola metà viene campionata per ottenere un simbolo intero. Il cappuccio TIP mantiene le sue mappe per faccia. Restano da confrontare l'illuminazione e la mappatura con fotogrammi nativi agli stessi angoli.

In fase di montaggio il PE italiano copia la rotazione della gemma (`0x437a77–0x437ab3`), applica la rotazione per colonna (`0x437ab6–0x437adc`) e trasforma l'ancoraggio della sede (`0x437ae1–0x437af7`). Le normali delle facce decorate nei GS dei tasselli puntano all'incirca nella direzione opposta alle normali esterne delle rispettive sedi in GEM.GS. La semplice traslazione del modello esponeva il dorso. Il porting compone la texture del tassello sulla faccia originale della sede, usando la normale esterna e l'asse verticale della sede. Le facce montate condividono così gli spigoli della gemma. I tasselli liberi e trascinati conservano la propria geometria. L'ordine ciclico verificato a `0x437d85` resta quello usato per la soluzione.

E13Z7 usa l’evento `use_inventory3` a `0x2490` e verifica il flag 220 a `0x249a`. Se il risultato è falso, lo script ripristina la pagina e azzera 164. Se è vero, consuma il sacco, riproduce E13D e CIN413B e chiude il dettaglio. In N3 e N5 gli inserti Smacker sono ancorati al panorama alle coordinate (380, 236), (1648, 234) e (2004, 234). I clic in N5 inviano gli eventi con `0x2b` in modalità 1. Il PE gestisce `ACTIVE_PLAY` col bit 7 a `0x419020`. La combinazione 351, 355 e 357 apre il filmato degli occhiali che abilita il pugnale.

### Chiesa, baule e prime carrozze

In E14/N1 il gestore `0x20ef` offre le scelte di Von Hess a `0x2090` e `0x20bc`. Esaurite le scelte, rimuove il pugnale dall’inventario, riproduce CIN414B e passa a E16. In E16/N1, la seconda risposta di Jennings abilita il baule. Nel PE Windows il dispatch di 52 a `0x4079cc` installa il gestore a `0x42d748`. Il codice a `0x42d9af` converte lo spostamento orizzontale in fotogrammi a passi di 25 pixel. P52 contiene due clip da dieci fotogrammi di 456×200. E16DR è l’immagine del vassoio e E16HS ne delimita la zona da afferrare. Sono composte a (96, 204). Il completamento delle lettere riprende lo script dopo il dettaglio, imposta 140 e 150 e passa a CD5A.

In T01 il clic sul posacenere a `0x22c6` porta da N1A a N1B tramite due filmati. Il corridoio verso T04A passa dalla pianta dei posti a `0x287c`. Le carrozze T04 usano gli stessi quattro panorami e applicano numeri e targhette in coordinate sorgente. Il PE a `0x419432` tratta MAP_PAUSE come un bit della vista corrente. ScummVM compone gli inserti prima di presentare il panorama. La transizione da T04F arriva in T03/N1 a `0x1422`.

Il comando 999 restituisce -4 a `0x407c97`. WMAP2 lo usa a `0x0552` per chiudere la mappa. I gestori di sconfitta in E05 e T04 lo precedono con EXIT_SAVE=0. L’interprete conserva entrambi gli esiti.

## Conduttore e valigia nel vagone bagagli

Analisi di T02.AEX, T03.AEX, GAMETEXT.TF e BD_WIN.EXE dell'edizione italiana. SHA-256 dell'eseguibile `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`. Gli indirizzi indicano VA dell'eseguibile oppure offset dei due AEX nei paragrafi che li nominano.

- Il dispatch di `0x2a` a `0x41a4c2` apre un dettaglio. Il percorso a `0x41a55b` per l'opzione 1 lo avvia in parallelo. Il dispatch di `0x2b` a `0x41a598` convalida il segnale di tipo `0x0b` e distingue la chiamata sincrona dall'avvio parallelo a `0x41a618`. Il ramo di `0x3a` a `0x41ab2b` ripristina l'indirizzo di ritorno mediante `0x418cd9`. Il motore gestisce i segnali sincroni di T02 e quelli paralleli che terminano senza attese.
- In T02 il menu a `0x1b91` offre la prima domanda sulle cabine quando è già stata riprodotta JP5T1E in T01. La scelta a `0x1b9e` chiama il segnale `ask_room_name` a `0x1d06`. L'opzione di confronto di `0x19`, impostata a `0x419c50`, fa scegliere a `0x41aaa0` il comparatore a `0x41659f`. Il comparatore cerca la stringa più breve nella più lunga ignorando le maiuscole. La risposta contenente Collins conduce a CO5T2IB nel ramo a `0x1d8a`. I telefoni di C02A e C06B continuano a usare il confronto a `0x416508`.
- In T03 il clic a `0x1ce3` chiama JP5T3A e avvia in parallelo il dettaglio `329` a `0x1f70`. Il dettaglio attende 100 decimi. Se la valigia è stata legata, il flag 198 attiva la seconda attesa da 100 decimi e, se scade, T03LOSE. Altrimenti la valigia cade e il flag 329 aggiorna il panorama attraverso `suitcase_check`. Lo spago si prende quando CO5T2IB è vero. La voce 298 di GAMETEXT.TF richiede la scena JP5T3A per l'uso in T03N2. Il segnale a `0x1d53` consuma lo spago e riproduce JP5T3B.
- Il motore ospita l'attesa della valigia in T03 e salva fase e tempo residuo nel formato 8. L'uscita verso T02 annulla l'attesa. Il modello di temporizzazione è circoscritto alla valigia di T03.

### Registro delle cabine

T02/N3 chiama la scrivania a `0x259e`. Il cassetto a `0x271e` conserva l’ultimo fotogramma della clip originale di 31 fotogrammi. La chiusura del registro passa a T02Z1AB.PCX prima di ripristinare la scrivania. Il registro a `0x27b6` usa le tre pagine e i flag 301–303. Le aree avanti e indietro si disabilitano ai due limiti. L'originale registra il nome della vista quando la apre, esclusi i blocchi di tipo 2, dalla chiamata a `0x411207` verso `0x41677b`. Il registro imposta così la scena `t02_room_assign`, letta in T04D a `0x1a93` per aprire la cabina di Winslow.

`winslow_door` a `0x1a1f` in T04D è un blocco di tipo 2 con ACTIVE. L'evento indirizza a T05 solo nel ramo verificato con il registro. Il blocco `t04doors` incrementa i tre flag 251–253, quindi riproduce CIN5T4B e CIN5T1C e termina con T03LOSE. In T05 i fogli di `trash` e `rune` sono disegnati sopra l'ultimo fotogramma dei filmati di apertura. Dopo CIN5T5A, il gestore di `rune_trap` riprende a `0x0c29` e usa T04D/N2 come ritorno.

### Cassa P59 e arrivo a Los Angeles

Il secondo colloquio di T02 abilita il dettaglio `baggage_chart2` attraverso CO5T2IF. Il nome della lista diventa una scena al momento dell'apertura, come il registro di T02. I controlli di T03/N2 e N3 leggono quel nome insieme al flag 247 per la cassa.

La cassa P59 carica gli elementi di `p59/puzzle.pl` a `0x42db04`. Il percorso di interazione usa venti hotspot, i venti valori della cassa a `0x499118`, la tabella delle aree disponibili a `0x499168` e le destinazioni dei pezzi a `0x4991c0`. L'ispezione del fondo tramite l'hotspot 19 abilita il terzo pezzo a `0x42f343`. Il risultato si verifica a `0x430c32`, con i due blocchi laterali ritirati, il quarto pezzo in posizione 18 e il terzo collocato come richiesto. A `0x430c77` il comando imposta il flag indicato dal chiamante, 247 in T03.

`tools/trace-p59.py` accetta il PE italiano in sola lettura e riproduce 19 clic logici fino a `0x430c6a`. La prova sostituisce grafica, audio e lettura dei clic e verifica la disponibilità degli hotspot prima di applicare ogni gesto. `--draws` elenca gli sprite e le coordinate Y in ECX, X in EDX passate a `0x4527d0`. `--hitboxes` registra le maschere assegnate ai pezzi dopo il calcolo delle coordinate a `0x42e31a`. Le tabelle iniziano a `0x4990e0` e `0x4993a0`, mentre la tabella degli sprite inizia a `0x499408`. I tre sfondi PCX sono centrati a (20, 15). Le maschere PBM usano l'indice 255 per la trasparenza e arrotondano la larghezza di riga al byte pari.

Il PE italiano registra le maschere di P59 con flag `0x2001` a `0x42de87` e `0x42e036`. Le cinque aree rettangolari di uscita e ispezione usano il flag `2` da `0x42e147` a `0x42e2bc`. Nel gestore `0x44f878`, il confronto a `0x44f926` verifica il bit 2 dell'evento per il primo gruppo, mentre `0x44f93a` verifica il bit 4 per il secondo. L'esecuzione controllata del gestore con il PE italiano ha confermato l'attivazione di un pezzo alla pressione e l'attivazione dei rettangoli al rilascio. L'arrivo all'ispezione azzera il rilascio in attesa a `0x42f494`.

Il PE italiano usa `P59_TEM2.MCG` in `0x42ffbb` e `0x4300e0` per scegliere una delle tre immagini del pezzo in mano. La mappa 480×640 memorizza le colonne dello schermo in sequenza. I gruppi SN, LN, HA e P rappresentano i due perni, la maniglia e la piastra. La tabella a `0x499618` fornisce il punto di presa per ciascuna immagine. ScummVM compone il pezzo sul fotogramma del baule al movimento del mouse e accetta sia il clic di posa sia il rilascio dopo un trascinamento su una destinazione valida.

Le tracce `0 11 5 19 2 7 3 17 2 15` e `0 7 1 12 6 1 10` verificano rispettivamente la maniglia sul coperchio col fermo abbassato e il perno lungo nel foro inferiore destro. La prima usa I29 e I2 per montare e riprendere la maniglia in alto. La seconda ridisegna il perno con I46 al movimento del fermo inferiore, lo cancella con I18 e usa I34 per riporlo nella sua sede. Il modo 92 collauda anche questi passaggi, le due viste interne, il flag 247, JP5T3E e la disattivazione della cassa. Rimane il confronto delle altre sequenze con il PE in esecuzione.

Con CIN5T5A e 247, T01 entra a `0x25dd`. Dopo i tre argomenti di Alice a `0x26d3`, `0x26ff` e `0x2727`, la visita successiva a `0x2756` riproduce AC5T1PA e CIN5T1B1 e passa a CD5B. L01 apre il telefono a `0x136b`. Il ramo Polizia imposta 64. ABC Trasporti richiede RC5L2IC2 e imposta 62.

Il dettaglio `phone_code` associa `L01S2.SMK` all'attesa di Jim con la cornetta. Il suo INIT chiama a `0x138f` il blocco esterno `0x1561`, che riproduce `JP5L1A` mentre Jim si avvicina. Il motore esegue questo INIT prima di mostrare l'attesa. Il modo 89 verifica l'ordine per entrambe le chiamate, seguite dalle rispettive conversazioni e da `TO5L1IE` quando Jim riaggancia.

Le varianti 7 e 8 nella tabella delle mappe Windows si trovano a `0x496fd0` e `0x497144`. La prima usa WMAP5A.PCX a 500×450. La seconda usa WMAP5B.PCX e un'animazione 56×76 a (0, 235), con gli indicatori 60–66 e quattro foto. WMAP11 aggiorna i flag 361–365 prima di restituire il controllo al chiamante.

### Spedizione L02

Il bidone a `0x2138` consegna l'oggetto 141. Il segnale inventario di `l02_shipping1` a `0x226b` apre `shipping2`, che presenta il menu nell'evento ACTIVE a `0x2435`. Entrambe le scelte consegnano la ricevuta 139. Il ramo espresso riproduce SC5L2IB1, quello standard SC5L2IB2. WMAP11 imposta un flag a ogni trasferimento. Per l'espresso sono 361, 362, 365. Prima di 365, la prima presentazione della ricevuta apre RC5L2PB per l'espresso e RC5L2IC1 per lo standard. La ricevuta rimane utilizzabile. Per lo standard i flag sono 361, 362, 363, 364, 365.

La voce 299 di GAMETEXT.TF contiene `~!rc5l2ic2~l02_receiving`. Il prefisso esclude il segnale quando il relativo filmato è già stato riprodotto. In L02 a `0x2679` il segnale apre il ramo dell'indizio. La pagina a `0x27ed` viene mostrata sul fotogramma finale di RC5L2IC2 e usa VO5L2A. RC5L2C2B e JP5L2B precedono il ritorno all'esterno.

Alcune conversioni SSK riportano la lunghezza integrale del primo fotogramma nei bit bassi del campo dimensione. Il motore aggiunge da uno a tre byte di allineamento in memoria quando la misura del file coincide con quella dei fotogrammi e comprende quei bit iniziali. Per SC5L2IB1 e SC5L2IB2, il resto di tre byte richiede un byte di riempimento.

In C30A la scelta a `0x25c6` riproduce MC330IB e apre il sottomenu Sì/No a `0x25dd`. L'SSK italiano dichiara 1977 fotogrammi, di cui gli ultimi sette hanno dimensione e tipo zero. Un riscontro indipendente con FFmpeg, dopo l'allineamento del primo pacchetto in una copia temporanea, mostra Cassandra nel fotogramma 1970 e non trova dati video nei sette pacchetti successivi. Il decoder dei filmati di scena avanza il tempo per i pacchetti vuoti in coda mantenendo il fotogramma e la palette già decodificati. Il modo 198 confronta entrambi fino al fotogramma 1977.

### Ufficio trasporti, museo e seconda mappa di Los Angeles

L03/N1 a `0x10c0` apre la scrivania a `0x1208`, il promemoria a `0x13c3` e l'archivio a `0x1524`. La settima cartella nel terzo cassetto, a `0x2082`, apre `right_file`, che mostra due pagine. Il gestore abilita L04 con il flag 63 se il colloquio SG5L4IA deve ancora avvenire. Il dispatch del comando 61 a `0x4079f1` installa la routine `0x430d64`. A `0x430db4` la routine conta le selezioni nell'intervallo eventi del cassetto, imposta il flag indicato dal chiamante al quindicesimo evento e azzera il contatore. In L03 è il flag 366, consumato da `wrong_file` a `0x25d4` dopo JP5L3EE.

La visita L04 riproduce CIN5L4A e SG5L4IA, cancella il flag 63 e torna a L01. L05/N1 ha due argomenti con Maxwell, a `0x066d` e `0x068b`. Il successivo clic a `0x06b0` riproduce CIN5L5B e torna a L01. In L06 il dettaglio `nsdrawer1` passa da L06Z6A a L06Z6B dopo aver preso la lettera 143. Il tovagliolo a `0x10d9` attende un secondo, riproduce VO5L6A e abilita L07 all'uscita.

L07/N1 usa l'oggetto 140, destinato a `L07N1` dalla voce 300 di GAMETEXT.TF. L'ingresso seleziona N2 quando la lettera 143 e le scene SG5L4IA e CIN5L5B sono registrate. Il secondo argomento di Lizzie a `0x1c60` avvia CD6A e trasferisce a L08.

Il nono record mappa del PE italiano a `0x4972b8` usa WMAP6A.PCX a 600×452 e WMAP6A.SMK a (0, 152). Le sette destinazioni usano i flag 67, 68 e 72–76. WMAP12 rende disponibili 367 e 369 con due viaggi distinti dopo CIN608B. L08/N1 aggiunge la maschera del lasciapassare a (2152, 368) quando 369 è vero e 147 è falso. Il ritiro usa VO608E, imposta 147 e 74 e rimuove la maschera. Lo script apre in ACTIVE il primo menu di Maxwell in L08/N2.

### Vicolo, camera e armadietti del CD6

L08 trasferisce da N2 a N3 dopo CIN608C. L'INIT di N3 a 0x28b0 imposta NEXTNODE con riga 106 e colonna 715. Il passaggio applica questi valori alla prima inquadratura. Il caricamento conserva l'inquadratura salvata.

L09 chiama i sottomenu di Ike dal gestore a 0x21fb. L'opcode 0x3b chiude a 0x41ab34 l'istanza concorrente dell'evento indicato. Nel motore annulla la relativa attesa se presente. IB6A1B1 o IB6A2B1 abilita JP610A da L10/N3. Il filmato abilita il comando che apre la finestra, con inserti a (0, 274) e (2493, 274). Il rientro e il caricamento ricompongono gli inserti usando la scena L10Z1.

L11 entra in quattro viste di tipo 4 da 600×600. Gli eventi di L11Z1, L11Z1A1, L11Z1B1 e L11Z1C1 riproducono tre clip Smacker da 4, 21 e 13 fotogrammi. La vista fissa scorre sulle 120 righe eccedenti a 640×480. La stessa riga iniziale vale per presentazione, puntatore e clic. La geometria e il trascinamento vanno ancora confrontati con la versione Windows. Il passaggio finale a 0x0c91 trasferisce a L12. In L12 il dettaglio a 0x0aad consegna la chiave 145 e registra JP612B. Il ritorno richiama L11 con from_l12.

Nella stazione L14 controlla 145 prima di abilitare i gruppi di armadietti. L'armadietto 37 a 0x1b6a riproduce JP614A e apre es_locker. L'evento della ricevuta a 0x1d6f registra 144 e abilita L15 con 73. Gli altri armadietti riproducono JP614B.

### Valvole e manometri P32

Il PE italiano (SHA-256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`) smista il comando 32 da `0x4078ad` a `0x42498c`. C35B/N27 lo avvia a `0x40a1` con il flag 230. Le tabelle `0x498170`, `0x498198` e `0x4981c8` danno rispettivamente le posizioni dei manometri, le origini delle valvole e i centri per l'angolo del mouse. Il riferimento usa P32_ANS.BBM alle coordinate locali (246, 355).

Il trascinamento supera otto gradi per ogni avanzamento. I tratti `0x425260` e `0x42541e` impongono gli arresti delle valvole. P32.INI imposta le pressioni e i coefficienti per ciascuna valvola. Il motore limita le pressioni fra 1 e 400. La divisione intera per 20 seleziona uno di 21 fotogrammi e il confronto originale a `0x425656` usa il numero di fotogramma a partire da 1. Il rilascio con tutti e quattro i manometri sulla tacca di riferimento assegna il flag 230. La soluzione è stata verificata con clic e trascinamento sul desktop Windows nelle risorse originali.

### Camminate di C35B e sbarre P34

C35B/N1 e N26 inseriscono comandi 0x22 e 0x2d fra filmati della stessa camminata. Il gestore risolve il collegamento senza perdere l'arresto dei suoni, la dissolvenza e il rettangolo del filmato. NEXTNODE conserva la colonna e l'orientamento della bussola. C35B/N27 sospende la progressione durante P32 e riprende dalla condizione sul flag 230.

Il record della grata di C39B/N1 a `0x08b1` parte dalla colonna 1880 e dalla riga firmata −6, con dimensioni 226×85. Nel PE italiano `0x4111c7` estende il segno della coordinata durante la registrazione e `0x40d904` limita il puntatore alla finestra prima di proiettarlo nella sorgente. ScummVM conserva la riga firmata nel rettangolo e usa la stessa proiezione per puntatore e clic. Il gestore AGES riproduce CIN339B2 e disabilita l'area. Nei dati italiani altre dodici aree panoramiche iniziano sopra la riga zero.

Il comando 34 entra nel PE italiano a `0x425778` tramite `0x4078c3`. Le tabelle da `0x498208` a `0x4982f7` contengono le aree delle leve, le dimensioni, le origini delle clip delle leve e delle sbarre. Gli otto segmenti L hanno cinque fotogrammi e i sei segmenti B ne hanno 26. A `0x425d81` il gestore confronta le sbarre con la riga della leva in P34.INI. Il valore 99 lascia la sbarra nella posizione corrente. A `0x425f41` sei sbarre aperte assegnano il flag 231. Il motore usa il passo di 50 ms per le leve e quello di 30 ms per le sbarre.

L'opcode AGES 0x19 apre il campo del nome nel deposito a C06B/0x135c con stile 2 e dal conduttore a T02/0x1d10 con stile 1. Nell'eseguibile italiano il ramo 0x419c14 chiama il selettore 0x40822a e il costruttore 0x45cf01 con un massimo di 60 byte. Gli stili 1 e 2 usano la struttura 0x49ed0e, SMALL.FNT e il flag 0x40. Le ancore verticali a 0x4082ed e 0x4083a1 sono rispettivamente 395 e altezza schermo meno 20. Il posizionamento a 0x454605 riporta il controllo entro lo schermo. Il costruttore a 0x45d09c calcola la larghezza dal numero massimo di caratteri, dalla media degli avanzamenti del font e dalla larghezza del titolo. I test Win32 collaudano le due posizioni, le lettere e l'avanzamento dello script. Rimane il confronto pixel per pixel con l'originale.

Per l'opcode 0x18, entrambi gli stili di scelta passano i flag `0x0a40` da `0x40822a` a `0x459660`. Il renderer `0x45b68e` usa la mappa dei colori a `0x496368` per le voci normali e quella a `0x49636a` per la scelta evidenziata. In SMALL.FNT l'indice 1 è trasparente, quindi le due mappe applicano rispettivamente il rosso 254 e il nero 0 ai pixel dei glifi. L'inizializzazione a `0x40332b` assegna il colore 248 al riquadro di selezione. Il testo usa l'altezza del carattere per il centraggio verticale a `0x45bc03`. Le frecce a `0x408074` dipendono dal flag di scorrimento derivato dal numero di scelte.

Nel renderer della cabina il percorso a 0x40c15f usa il blit piatto a 0x40df38 con la finestra standard da 600 × 300. Il gestore degli hotspot a 0x40d904 respinge i punti fuori dalla finestra. Per il tipo 4 il ramo a 0x40d947 usa la riga della camera e sottrae metà della larghezza dal centro orizzontale. I due ingressi di C06B a 0x1147 e 0x117d impostano NEXTNODE (244, 516). L'origine sorgente è quindi (216, 244). Windows Live Test in modalità 166 verifica le fasce e la selezione del telefono con il puntatore.

La cabina, il disco del telefono e le schermate statiche di trasferimento ricalcolano l'hotspot del puntatore dalle coordinate correnti dopo le interazioni modali. Un movimento durante una schermata figlia può essere già stato consumato al ritorno. Il clic usa la stessa geometria del puntatore, comprese le fasce inattive della cabina.

### Panorami parziali, finestra L11 e filmato della rotazione

Il PE italiano legge il profilo della vista al ramo 0x4182c4. Nel record AGES di tipo 3 il valore è la word a +8. Il profilo 24 usa una larghezza angolare di 2560 pixel e una focale di 400 anche se il supporto è più stretto. C30 usa 1300 pixel, L05 ne usa 1784 e i panorami del treno esaminati ne usano 1280 o 1340. Le altre larghezze angolari indicate a 0x418310 sono 3072, 2432 e 2048. La routine a 0x40a460 produce la tabella di campionamento. Quando la larghezza angolare supera quella reale, 0x40d86d ferma la camera quando la prima o l'ultima colonna tocca il bordo della sorgente. Il clic usa la stessa proiezione. tools/inspect-panorama-projection.py confronta ogni pixel del riquadro a tre altezze con la tabella del PE e legge l'eseguibile in sola lettura.

Le quattro viste piatte di L11 usano la finestra standard da 600 × 300 in (20, 90). Il gestore window a 0x08d7 avvia la prima vista con riga 262 e centro orizzontale 300. Il riquadro scorre sulle 300 righe ulteriori. Il collaudo con il mouse apre le quattro viste dalla stessa funzione usata durante la partita e continua a L12. Le due fasce visualizzano il colore zero della palette sorgente.

Il ramo di rotazione continua a 0x40b860 usa lo spostamento del puntatore dal punto di pressione. Registra gli attraversamenti della giunzione e misura intervalli di 3000 ms. Dopo tre intervalli rapidi nella stessa direzione chiama JPSPINEE.TSH. ScummVM misura il tempo con il proprio ciclo di aggiornamento, interrompe il trascinamento durante il filmato originale e torna alla stessa vista con il puntatore. Il moltiplicatore del movimento è tarato per il ciclo di ScummVM. La proiezione, il conteggio e il tempo fra passaggi sono verificabili separatamente.

### Cadenza e ripetizione dei panorami Smacker

Nel PE italiano l'aggiornamento della vista a 0x40d590 attende 100 ms e passa a SmackNextFrame a 0x40d612. La SMACKW32.DLL originale con SHA-256 b373ebe0d82fea9562ff7f9d40325d24bfeb8d345a01e1b9eb12587b06cb15bc porta l'indice a zero a 0x1000513c se manca il fotogramma di raccordo. Con il raccordo, avanza all'indice uno a 0x10005129 dopo aver già presentato l'equivalente del primo fotogramma. ScummVM porta lo stesso intervallo nei panorami e mantiene il ritmo originale dei filmati narrativi. I due panorami senza raccordo nella raccolta analizzata sono C09S2 e C22S1.

## Etichette degli hotspot dei documenti

Il record HOTSPOT di tipo 9 usa la parola a +19 come offset nella tabella dei letterali. Nel PE italiano, il gestore a 0x41115b trasferisce il puntatore al testo nella struttura dell'area attiva. Il ramo del mouse a 0x44ee7c–0x44eed3 verifica il cursore e la presenza di testo. A 0x44a0c0 il motore misura la stringa con il font corrente. Le dimensioni del riquadro aggiungono quattro pixel a larghezza e altezza del testo. La composizione a 0x44a1cc–0x44a282 aggiunge il riquadro sotto il bitmap del puntatore e conserva il suo punto di aggancio. L'inizializzazione seleziona SMALL.FNT a 0x40335c dopo il caricamento a 0x4031e0.

In C01A, il rapporto di Finster usa i record 0x0c9a e 0x0cee del blocco police_report. I letterali 0x07bc e 0x07ed contengono le due voci italiane «Chiedi di Finster» e «Chiedi del detective». L'uscita e gli hotspot del fascicolo di copertina hanno un campo vuoto. Il modo 12 controlla le stringhe dei due record e il campo vuoto dell'uscita. Il test Windows del modo 67 controlla i pixel delle etichette e la loro scomparsa muovendo il mouse.

### Censimento delle etichette

`python tools/census-ages.py GAME_DATA/BDAHLIA/SCRIPT --hotspot-labels` raggruppa i record con cursore valido e letterale non vuoto, senza estrarre le risorse. Nei 122 AEX italiani ci sono 234 hotspot con etichetta su 2.344, distribuiti in 28 blocchi di otto script. Il conteggio include record condizionati dai flag e testi ripetuti.

| Script | Dettagli | Scene interattive | Contenuto |
| --- | ---: | ---: | --- |
| C01A | 2 | 0 | Finster e il detective |
| C30A | 0 | 1 | Lascia |
| C30B | 0 | 1 | Vattene |
| C31A | 19 | 0 | Articoli del fascicolo di Winslow |
| E11 | 0 | 8 | Entrato qui, nelle viste N1 e N2 |
| L03 | 85 | 0 | Codici delle cartelle nei tre cassetti |
| L05 | 0 | 2 | Esci |
| L14 | 100 | 16 | Numeri dei singoli armadietti e intervalli nel corridoio |

Il percorso di ScummVM arriva a showPagedDocument per C01A, per il blocco nominato di C31A e per i dettagli l03z e l14z. Il percorso dei panorami usa lo stesso font e la stessa composizione del puntatore. Il testo appartiene alla regione dell'evento AGES, anche quando due regioni portano alla stessa destinazione. La proiezione e le maschere di abilitazione sono quelle della selezione ordinaria. Un'etichetta rimane disponibile per un evento abilitato la cui azione non è ancora eseguita dal porting. Un esempio sono le porte già visitate in E11, per le quali INIT disattiva uno dei due record sovrapposti secondo il flag della porta. Durante il trascinamento la composizione torna al puntatore di navigazione.

### Sportello dell'ufficio e destinazioni dell'inventario

La voce 286 di GAMETEXT.TF contiene `~~c02_cabinet` per l'oggetto 126. C02A e C02B usano lo stesso record di panorama a 0x19b2 e lo stesso dettaglio C02Z8D a 0x1a08. Il punto 0x1a39 riproduce C02_DOOR.WAV. Il segnale a 0x1a69 avvia inside_cabinet a 0x1a8a e, al ritorno, chiude il dettaglio esterno. L'apertura registra la scena inside_cabinet. Il ramo del panorama torna direttamente all'interno nelle visite successive. I record 0x1abb e 0x1af1 aprono la lettera di Straus e il promemoria di Sullivan e ripristinano l'immagine C02Z8A. L'ACTIVE della lettera richiede VO102G.WAV, presente soltanto in P1A nei dati italiani. Il motore cerca prima sul disco corrente e poi accetta la risorsa univoca dagli altri dischi.

Il confronto dei record 260–319 di GAMETEXT.TF con i 122 AEX italiani ha trovato 18 blocchi che ricevono `use_inventory` o una variante numerata. Lo stesso sportello ricorre in C02B e la serratura P15 ricorre in C16, C16A e C16B. Il dettaglio dello sportello, P15 e i dettagli che già usano gli oggetti in C19A, E13 e L17 condividono ora il comando di inventario configurato e l'accesso dalla barra. Gli armadietti L14 verificano la chiave attraverso il flag 145. E08MID1 e E10Z3 hanno segnali propri, descritti nella sezione seguente.

### Manufatto E08 e pezzi di roccia P47

In E07 il dettaglio `e07h3z4` raccoglie il manufatto 133 (`E07.AEX` 0x4c18). In `E08.AEX` 0x0a84 il segnale di inventario lo rimuove, riproduce E08MID2 e chiama il dettaglio animato E08MID3. Il clic sulle rune riproduce JP408B e registra la nota 328. La porta ritorna a E07 via `t08_12`; quella di E10 usa `t10_24`. Il rientro riattiva tavola di illuminazione e audio della torcia.

Il panorama E08S1 è nel blocco N1 a `0x0771`. I clic gemelli del sarcofago e dello scudo (`0x07ce` e `0x081e`) richiamano i gestori sull'altro lato della giunzione. Il contenitore a `0x0844` apre E08Z2 e il clic interno a `0x0bc0` apre E08Z3. I vasi e le nicchie usano gli altri dettagli E08Z. I primi piani di tipo 1 usano clip Smacker con fotogramma di raccordo. Continuano ad animarsi mentre il dettaglio accetta i clic. Il modo 186 riproduce tutti questi rami, prova il riavvolgimento dello scudo e verifica che riesaminare il sarcofago non aggiunga di nuovo la nota 328.

Il clic sulla porta di E08 a `0x0994` avvia CIN408B e trasferisce il controllo all'ingresso `t08_12` di E07. Il ciclo del panorama registra le aree di E08 ed E10 come fa per E11. Il modo 186 invia pressione e rilascio del mouse ai dettagli e alle due porte nella vista normale.

La vasca di E10/N1 a `0x0720` inizia alla colonna `0xffff`, pari a −1. Il PE italiano estende con segno le coordinate del record a `0x4111bb–0x4111d4` e la verifica del rettangolo legge l'ascissa con segno a `0x44c9c2`. L'area larga 65 pixel attraversa la giunzione del panorama circolare. In ScummVM il confronto con la posizione proiettata considera entrambi i lati della giunzione. Le due aree gemelle di E05 usano lo stesso valore.

In `E10.AEX` 0x0870 il contenitore riproduce CIN410B e assegna l’oggetto 134. Il segnale 0x09c9 lo rimuove, riproduce CIN410D e sospende l’interprete sul comando 47 a 0x09f1. Se il flag 245 è attivo, prosegue con JP410A e la nota 330. Altrimenti abilita il clic 3 (0x0a4f), che richiama il segnale con `0x2b`, senza richiedere un altro oggetto.

Nel PE italiano BD_WIN._XE (SHA-256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`) il dispatch 47 a 0x4079ac entra a 0x42ccac. Le tabelle (Y, X) per inventario, vasca e disposizione attesa sono a 0x498fa0, 0x499010 e 0x499080. Il confronto a 0x42d3c4–0x42d48b richiede le ascisse crescenti della prima fila e uno scarto massimo di dieci pixel per asse dalle distanze previste delle altre due. La collisione a 0x42d565 usa i pixel opachi. L'indice 255 è trasparente. Il compositore a 0x407210 usa P471_OP.SMK in scala doppia e P471.LTB a 32 livelli. P470 e P471 attingono le immagini e le maschere dei dodici pezzi da PUZZLE.PL. Le due copie originali del pacchetto sui dischi italiani coincidono.

### Presentazione dei filmati Smacker interlacciati

Il PE italiano registra la destinazione in `SmackToBuffer` a `0x412b74` e `0x44c245` con l'ultimo argomento zero. In SMACKW32.DLL (SHA-256 `b373ebe0d82fea9562ff7f9d40325d24bfeb8d345a01e1b9eb12587b06cb15bc`) il ramo `0x10006b70–0x10006b8d` raddoppia il passo di scrittura e dimezza il conteggio delle righe interlacciate. Con un buffer 640×480 inizializzato a 127 e le chiamate originali `SmackOpen`, `SmackToBuffer` e `SmackDoFrame`, BS101A.SSK e CIN110B.SSK modificano 148 righe pari e nessuna dispari. C10S2.SMK modifica tutte le 452 righe. Dei 646 SSK sfusi rilevati nei dati italiani, 554 dichiarano il flag di interlacciamento.

La resa predefinita usa le righe duplicate prodotte dal decodificatore condiviso. L'opzione ScummVM «Resa video originale» applica le righe alternate ai filmati di scena Smacker e ai segmenti IAVF con interlacciamento verticale. Il modo 6 confronta i pixel con entrambe le impostazioni e verifica anche un filmato progressivo. Restano da confrontare le transizioni che nell'originale conservano un contenuto sotto il filmato e gli artefatti già presenti nella sorgente.

### Volume dei filmati

I filmati Smacker e la traccia PCM dei filmati IAVF (`.TSH`) passano per il volume delle voci in ScummVM. BDMUS e il cursore Musica restano sul canale della musica. Nelle risorse italiane il livello RMS dell'intera traccia è di circa −15,8 dBFS per BDINTRO, −23,3 per JPSPINEE e −28,6 per JP102A, con picchi vicini a 0 dBFS in tutti e tre i casi. Il motore conserva le differenze di livello incise nei dati. La prova `-MovieAudio` cattura l'uscita del mixer con i due volumi impostati separatamente e verifica che la riproduzione arrivi alla fine in entrambi i casi.

### Barra di gioco

Il PE italiano centra TB0.BBM a `0x415954–0x415977` e limita il pannello al rettangolo dello schermo. La registrazione degli hotspot aggiunge 21 a Y a `0x415a56` e 14 a X a `0x415a79`, passando poi alla riga successiva con un incremento verticale di 18 a `0x415aac`. Le immagini TB1–TB8 misurano 88×18 pixel. Sovrapporle al pannello a (14, 21) copre per intero le scritte corrispondenti. L'origine invertita lasciava affiorare le scritte sottostanti e spostava le zone di clic.

### Volume musica in Opzioni

Il PE italiano centra OPTION1.BBM a `0x409506–0x40951b`. Il controllo della musica è a (25, 30) rispetto al pannello e ha larghezza 155 (`0x409531–0x409571`). Il pomello OPTION2.BBM misura 5×20 pixel. Il ramo orizzontale a `0x450354–0x45037c` sottrae la larghezza del pomello prima di convertire il valore in una posizione, per una corsa di 150 pixel. Il porting usa la stessa corsa in entrambe le direzioni di conversione, preserva il punto di presa e applica il valore al mixer di ScummVM durante il trascinamento.

### Codici degli enigmi

Nel PE italiano con SHA256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`, `0x4168ce` inizializza la sequenza e `0x41690d` avanza di un carattere alla volta. Un errore azzera la posizione. L'ultimo carattere attiva l'operazione dell'enigma. Il porting accetta anche le maiuscole e azzera una sequenza parziale quando cambia il focus.

Le chiamate di riconoscimento sono a `0x41d8ad` (P8), `0x41eedc` (P11), `0x41f6b5` (P14), `0x420872` (P15), `0x42112d` (P21), `0x4220d7` (P22), `0x4231bd` (P27), `0x42501a` (P32), `0x425c87` (P34), `0x42637e` (P35), `0x426a5f` (P36), `0x4273e2` (P38), `0x42821a` (P39), `0x428fe3` (P40), `0x429e9d` (P41), `0x42b334` (P44), `0x42bca4` (P46), `0x42d09a` (P47), `0x42e51b` (P59), `0x431182` (P67), `0x431b49` (P68), `0x433ad4` (P73), `0x4347e5` (P76) e `0x4380fe` (gemma P2, identificata come P26 nelle guide). Il ripristino delle rune usa `0x438136`. Il codice diagnostico globale a `0x4115f4` è distinto dai codici degli enigmi. Il riscontro REA delle stringhe è `ev_fb177e7f96c38da5632a2154b683bc75e3a615b1b0a9a6970127593c4dff053b`. I puntatori a `ladybug` e `boxtop` sono stati riscontrati anche nel disassemblato a `0x427a59` e `0x42db85`.

E09 chiama P46 dal dettaglio `e09mid` a `0x0995`, con risultato 244. Nel PE, `0x4079a2` chiama `0x42b688`. `P46_INI.INI` definisce la griglia, i 27 blocchi mobili e le quattro caselle da liberare. `0x42b90f–0x42b93e` costruisce le coordinate con passo 53. `0x42cb56` controlla le caselle dopo lo spostamento. Il comando usa PCX e BBM originali. Dallo stesso ramo di successo AGES prosegue con JP409A ed `e09mid1`.

Nel PE italiano con SHA256 `df9a2634e3f6403d37a019a28b2a16ea53e66fbbdbd1fb647fb29cde810c9c43`, `0x42b6c8–0x42b723` carica `P46_MOVE.WAV`, `P46_HIT.WAV`, `P46LOCK.WAV` e `P46UNLOK.WAV`. Le chiamate di riproduzione nel movimento sono a `0x42c7ae` per UNLOK e `0x42c7c1` per MOVE. A `0x42ca54` parte HIT e a `0x42ca60` si ferma MOVE. Il ramo che confronta nuovamente i quattro angoli può riprodurre LOCK a `0x42cac0`. La directory di P46 contiene anche quattro BBM `P46_H0`–`P46_H3` larghi 178–211 pixel. La traccia statica individua le risorse e i punti di chiamata. Resta da confermare il loro effetto durante il trascinamento nel gioco originale.

Il PE supera la soglia di cinque pixel nei rami da `0x42be67` a `0x42c4b0`. Il ciclo di disegno decrementa l'intervallo iniziale di 60 ms a `0x42c88d` e fa avanzare i fotogrammi di cinque pixel a `0x42c9f8–0x42ca01`. A `0x42cb05` riposiziona il puntatore. In ScummVM un trascinamento valido anima una cella e riallinea il puntatore quando il tasto è ancora premuto. Ogni scivolata riproduce MOVE e HIT. UNLOK accompagna la liberazione di un angolo e LOCK il suo riempimento.

Nel selettore dell'inventario italiano, `0x408b22` riconosce la voce 35, `0x408b27` verifica il flag 248 e `0x408b4e` chiama P67 finché il meccanismo è chiuso. `candycane` riconosce l'ultima lettera a `0x431182` e imposta lo stesso risultato a `0x431198`. Poi l'inventario carica INV35. Il suo evento a `0x259b` permette di raccogliere la mappa, flag 149.

## C33A e il solitario P78

Il comando in `C33A.AEX` a `0x17d0` apre `c33z3` (`0x1d40`). Il suo hotspot a `0x1d71` invoca 78 senza argomenti a `0x1d8a`. Al ritorno, `0x1d95` azzera la tavolozza, `0x1d9b` pulisce lo schermo e `0x1daa` ripristina il dettaglio.

Nel PE italiano il dispatcher `0x407a65` chiama `0x435490`. Le tabelle `0x499a00`, `0x499a28` e `0x499a78` forniscono rispettivamente occupazione iniziale, posizioni dei fori e posizioni dei pioli. La routine carica `P3A/PUZZLE/P78/PUZZLE.PL` (SHA-256 `54471c65172dd48e6ef30e9ca367d425b931916447b3f8b68db53df9ea35e601`). Usa il PCX di sfondo, dieci coppie di sprite per fori e pioli, undici stati del mucchio, il piolo durante il movimento e il bitmap di selezione del mucchio.

Il prelievo dalla tavola è a `0x435a78`, quello dal mucchio a `0x435bbd`. La posa in un foro vuoto è a `0x435dbf` e usa `C33IN.WAV`. La posa nel mucchio a `0x435e72` usa `C33DROP.WAV`. Il filtro a `0x435d65` controlla soltanto l'occupazione della destinazione. Entrambi i rami di posa tornano al ciclo di input. Conteggio e occupazione sono locali alla finestra. Queste osservazioni vengono dal disassemblato statico del PE italiano.
