# Black Dahlia per ScummVM

Motore sperimentale per **Black Dahlia (1998)**, edizione Windows. Nel menu, **Nuova partita** avvia gli script originali e riproduce i filmati di apertura fino al primo panorama di `C02A`. Un clic sinistro, Esc o Spazio salta il filmato corrente. Usa le frecce orizzontali o trascina con il mouse per esplorare il panorama. Ai bordi, le frecce originali indicano il verso di rotazione. Tieni premuto il tasto sinistro su un bordo per ruotare in continuo. I puntatori sono letti dai file BBM dell'installazione, inclusi palette, trasparenza e punto di aggancio.

L'interprete AGES 2.50 segue gli ingressi di `BD.AEX`, `C01A.AEX` e `C02A.AEX`. Nel primo panorama si può accendere la luce e ispezionare le rune. Le aree della mappa nei due uffici permettono di passare dal proprio ufficio a quello di Sullivan e tornare, usando la prima mappa animata. I sottotitoli, l'inquadratura verticale, le altre interazioni, i dialoghi, gli enigmi e i salvataggi richiedono ancora sviluppo.

Nel panorama premi **D** o fai clic destro per aprire la vista diagnostica dei dettagli PCX disponibili. Un clic sull'immagine riporta al panorama.

Premi **V** nel panorama per aprire **Filmati della scena**. Il motore apre i file originali `.tsh` in formato IAVF e usa l'alias Smacker `.ssk` quando manca il file con quel nome sul disco. Un clic o Spazio interrompe la riproduzione e riporta al panorama.

Dal menu scegli **Panorami** per sfogliare i panorami video Smacker e panorami statici PCX citati dagli script AGES e aprirli dalle cartelle dei dischi. L'elenco distingue le varianti dello stesso file su dischi diversi. Dettagli e filmati vengono cercati sul disco del panorama e, in sua assenza, sugli altri dischi se il nome identifica un solo file. **Backspace** torna al menu dopo la visione.

## Compilazione

`--boot-param=9` esegue la stessa apertura di **Nuova partita** e termina dopo la visualizzazione del primo panorama.
`--boot-param=10` verifica l'accensione e lo spegnimento della luce, la composizione delle immagini e la scoperta delle rune con i dati originali.
`--boot-param=11` riproduce i trasferimenti di andata e ritorno nell'ufficio con la luce accesa e spenta.
`--boot-param=12` verifica gli otto punti di ispezione semplici nei due panorami dell'ufficio e le aree di uscita dai dettagli PCX. Durante la partita questi dettagli si aprono cliccando gli oggetti.
`--boot-param=13` verifica la prima mappa, l'illuminazione animata, i flag di accesso e il trasferimento fra il proprio ufficio e quello di Sullivan.
`--boot-param=14` verifica l'ingresso a C06A dalla mappa, le due camminate da N2 e la visualizzazione dei panorami video di arrivo.
Il test apre anche le animazioni del cassetto centrale e dell'archivio e verifica il ritorno attraverso i rispettivi eventi di uscita, l'articolo e i due documenti con quattro pagine.
Nel cassetto centrale sono disponibili l'articolo e le quattro pagine delle note naziste, con ritorno al cassetto tramite gli eventi AGES. Nell'archivio si possono sfogliare le note Pensky, con attesa e voce introduttiva. Entrambi i documenti mostrano i puntatori originali di uscita e cambio pagina. La raccolta richiede ancora sviluppo.

Su Windows, `tools/test-engine.ps1 -Engine <scummvm.exe> -GameData <cartella-gioco>` verifica il rilevamento ed esegue i test `7` e `12`. `-Modes` seleziona altre prove; `-DllDirectory` indica eventualmente la cartella delle librerie della build. I log vengono conservati nella cartella temporanea, fuori dai dati originali e dal repository.

1. Copia `engines/blackdahlia` in `engines` nei sorgenti di ScummVM.
2. Aggiungi `--enable-engine=blackdahlia` al comando `configure` o `create_project` e ricompila.
3. In ScummVM usa **Aggiungi gioco** e seleziona la cartella che contiene `BDAHLIA` e `P1A`.

Il collaudo su Windows x64 ha verificato il rilevamento e la riproduzione dei 61 fotogrammi del panorama da 2.560 × 512 pixel con dispositivi SDL simulati. Il test grafico Windows ha verificato il trascinamento, i due bordi e le frecce da tastiera. L'opzione `--boot-param=1` verifica il caricamento dei dettagli e riproduce il panorama fino all'ultimo fotogramma. `--boot-param=2` apre direttamente la vista interattiva. `--boot-param=3` apre direttamente il menu. `--boot-param=4` verifica l'apertura dei filmati della scena e riproduce per intero il più breve. `--boot-param=5` scansiona gli script e decodifica il primo fotogramma di ciascuna voce del catalogo. Per l'edizione esaminata sono state verificate 261 voci, di cui 116 panorami statici PCX, e risolti 429 riferimenti a risorse su altri dischi. `--boot-param=6` verifica i file IAVF dell'installazione. Nel collaudo sono stati aperti 41 file, decodificato il primo fotogramma di tutti gli 86 segmenti e riprodotto per intero il clip più breve. `--boot-param=7` convalida 122 script AGES, 1.516 blocchi, 3.069 gestori di eventi, 16.085 istruzioni e 3.233 destinazioni di salto. Il test esegue le assegnazioni iniziali dei flag 20 e 21 e verifica il trasferimento al primo panorama.

## Formati

Il motore individua l'edizione tramite le impronte di `BD.AEX`, `MAINMENU.SMK` e `BDINTRO.TSH`. Il lettore IAVF ricostruisce i segmenti Smacker in memoria e usa la posizione sulla traccia PCM per temporizzare i fotogrammi. Le risorse originali si leggono dall'installazione dell'utente.

Riferimenti tecnici [MultimediaWiki IAVF](https://wiki.multimedia.cx/index.php/IAVF) e [analisi IAVF di Alex Bevilacqua](https://alexbevi.com/blog/2026/07/15/reconstructing-rippers-iavf-media-pipeline/).

Codice GPL-3.0-or-later. La copia del gioco è richiesta per l'esecuzione.

Lo [stato di sviluppo](PROGRESS.md) riporta le funzionalità disponibili, i limiti e i test di regressione.

## Viste collegate

Premi **N** nel panorama per vedere i passaggi locali ricavati dagli eventi AGES. Per provarli, scegli **Panorami**, poi `C06A.AEX` con `C06S2A.SMK`. Sono disponibili N1 e N3. Il selettore espone le destinazioni senza eseguire le condizioni e le azioni intermedie degli eventi. Nei passaggi lineari il motore riproduce in ordine i filmati di camminata indicati nello script. `--boot-param=8` verifica i due collegamenti di `C06A.AEX` il passaggio con due filmati tra N2 e N5 di `C35B.AEX` il collegamento diretto da `E03.AEX` a `E02.AEX` e le due varianti del filmato di camminata in `C02A.AEX`, selezionate dal flag AGES 319. I trasferimenti verso un altro script vengono mostrati quando il gestore contiene un passaggio diretto, eventualmente preceduto da filmati di camminata supportati.
