# Sviluppo rimanente

- [ ] Completare il runtime AGES per gli altri contesti di chiamata, gli eventi e i comandi ancora privi di semantica. Sono verificati l'apertura, gli ingressi della prima mappa, il trasferimento C02A → CD1B → C09B in presenza dei prerequisiti, la biblioteca, il telefono di C06B, il santino di C07B, il recupero della foto dalla valigia P7 e il ritorno da Louie. Proseguire dall'identificazione in C03B e dall'uso della foto per entrare in C10B.
- [ ] Completare il confronto visivo dell'incontro C10B con l'eseguibile originale. I modi 129 e 135 coprono i percorsi attraverso N2B e N3B fino a C12A. I modi 29 e 134 verificano la sconfitta a tempo e l'esaurimento dei sei colpi. Il modo 128 copre il colloquio con Merylo e il ramo vincente da Louie a C12A. Resta da provare il ramo diretto di sconfitta da N1.
- [ ] Verificare anche la risposta alternativa del dialogo di C12A/N0 e i dettagli di N1. Il percorso PM212IA1 fino al primo panorama e il proseguimento a C13A e C16A sono verificati.
- [ ] Completare la presentazione dell'apertura. Applicare i sottotitoli e confrontare palette, audio e orientamento con l'originale. La proiezione ordinaria applica l'inquadratura verticale di `NEXTNODE` e permette di spostarla fino ai bordi superiore e inferiore. Completare l'ispezione dei dettagli e gli eventi al ritorno in `C01A/N1`.
- [ ] Ricostruire le condizioni e la progressione di tutti i capitoli, inclusi i percorsi alternativi, i blocchi e il finale.
- [ ] Confrontare visivamente orientamento, proiezione ordinaria, camera, input, puntatori, aree interattive e transizioni con l'originale. I panorami Smacker con fotogramma di raccordo ripetono il ciclo. Il modo 8 verifica il profilo dei panorami parziali con i due limiti orizzontali. I modi 166 e 175 collaudano le viste fisse C06S6 e L11. Il modo 176 verifica che JPSPINEE completi la riproduzione dopo il rilascio del mouse in entrambe le direzioni e che il puntatore riprenda a muoversi. Il modo 177 verifica C09S2 e C22S1 senza fotogramma di raccordo. Restano il confronto della velocità di rotazione con l'originale e le altre varianti di movimento.
- [ ] Completare ispezione, raccolta e uso degli oggetti. L'inventario originale si apre con I o dalla barra e usa i nomi e le regole di GAMETEXT.TF. In C09N1 sono collaudati il sacco di rune e lo schedario. Il santino usa entrambe le facce originali da INVENTOR.AEX. Verificare la carta intestata ed estendere le regole agli altri oggetti.
- [ ] Completare le viste speciali di Invito (P26) e Pezzi di roccia (P47). I blocchi INV27 e INV34 sono vuoti in INVENTOR.AEX e l'eseguibile li apre tramite gestori dedicati. La Cianografia carica WMAP5A.PCX nell'inventario. Resta il collegamento diretto alla navigazione della mappa. Verificare anche la serratura della cassetta, P14 e i rientri dalle viste speciali del bastone e del telegramma.
- [ ] Completare le interazioni all'interno dei cassetti animati oltre l'articolo e le note naziste. Il modo 16 verifica la raccolta della pistola, il flag 100 e la ripresa del chiamante fino alla chiusura della lista. Restano le altre raccolte e il confronto con l'eseguibile originale.
- [ ] Proseguire la prova continua 120 da `desk_note` fino a Louie. Il modo 120 arriva a C09B con 100, 102, 105 e JP102PH ottenuti durante il percorso. Il modo 19 verifica anche i blocchi della seconda mappa.
- [ ] Confrontare i puntatori specifici dei singoli eventi con quelli originali. Nel panorama sono disponibili il puntatore delle aree attive, la rotazione ai bordi e il trascinamento. Le note naziste e Pensky hanno puntatori di uscita e navigazione, inclusa l'animazione; la raccolta resta da implementare.
- [ ] Estendere la gestione dei dialoghi AGES. Il panorama supporta le chiamate a sottomenu e dettagli, il ramo C05A che sblocca C06A, i due argomenti e il filmato alternativo di N1 e il dialogo esauribile di N3. Le scelte usano il carattere, la palette e le frecce originali. Restano da verificare le altre risposte e i contesti di chiamata, il confronto visivo delle due disposizioni con l'eseguibile originale e i sottotitoli.
- [ ] Applicare NOTEBOOK negli altri contesti AGES e includere le note nei salvataggi. La prova 12 verifica la scelta del fascicolo nel gestore di Sullivan, la registrazione dell'invito e il controllo originale contro i duplicati.
- [ ] Estendere la mappa dalla settima variante in poi. Le prime sei varianti usano la geografia DISKGEOG.DEF. Il modo 50 verifica le destinazioni speciali dei flag 256 e 257. Collaudare tutto il percorso di ritorno dai sogni e confrontare con l'originale la composizione delle foto e l'illuminazione.
- [ ] Implementare e collaudare tutti gli enigmi, incluse soluzioni, errori, reset e stato persistente.
- [ ] Confrontare con P7 originale il trascinamento, le sovrapposizioni e la presentazione della foto. Il modo 25 verifica l'accesso, lo spostamento dei fogli, la raccolta e la riapertura della valigia.
- [ ] Confrontare l'enigma P8 con l'originale. Il tavolo mostra i 61 frammenti mobili e le 30 maschere rosse, con coordinate condivise e persistenti. Il modo 22 verifica anche il preset originale da P8.INI. Verificare la resa cromatica, l'interazione con tutti i frammenti e l'uso dell'indizio nella storia.
- [ ] Integrare filmati, musica, audio di scena, effetti e le relative transizioni nella progressione.
- [ ] Completare l'interfaccia usando le risorse originali. Menu principale, Opzioni con rimappatura dei tasti, Salva, Ripristina, inventario, taccuino, Guida, barra dei comandi e scelte dei dialoghi leggono gli asset del gioco. Salva permette di modificare il nome e sovrascrivere una scheda con conferma da tastiera. I margini sfogliano il raccoglitore, con il numero di pagina originale ruotato. Ripristina mostra la conferma sul retro della fotografia SAVE3. L'inventario usa SMALL.FNT, le frecce, l'avviso DBMENU per l'elenco vuoto e il suono del rifiuto originali. Il sacco apre P2 dal suo punto interattivo. Le anteprime alte di tipo 4 conservano la scala originale, con trascinamento e cambio pagina verificati dal modo 174. Restano le anteprime animate o gestite dai comandi speciali, le altre notifiche, la presentazione delle fotografie e il confronto visivo con l'eseguibile originale.
- [ ] Implementare e verificare vittoria, sconfitta e game over, inclusa la possibilità di riprendere.
- [ ] Verificare il rilevamento e l'avvio sui layout originali disponibili senza preparazione manuale, incluse varianti e immagini disco ove presenti.
- [ ] Ripetere un collaudo completo dall'apertura ai titoli di coda e documentare la copertura dei rami, delle soluzioni degli enigmi e dei salvataggi. Correggere ogni bug bloccante emerso.

- [ ] Verificare il posizionamento originale dei controlli di P15, la ripresa dopo un tentativo interrotto e il percorso continuo fino all'uso del dente. Sono collaudati la chiave della cassettiera e il recupero del dente.

- [ ] Collaudare da C12A a C15A tramite la mappa. Il modo 32 verifica le ceneri, il taccuino e lo sblocco di C15A. Completare il confronto della dissolvenza MUSIC=FADE. Il modo 41 verifica i dialoghi DW215IB, DW215IC e DW215ID.

- [ ] Verificare gli altri dettagli dello studio e confrontarne la resa con l'originale. I modi 132 e 133 verificano i prerequisiti di CD2B durante la partita, la cassaforte, il fascicolo e il passaggio a C12B.

- [x] Verificare insieme C15A, C17A, il carretto, il vaso e l'armadio di C19A. I modi 131 e 132 ripartono dai salvataggi della partita e verificano l'invito, il dente da C16A, i colloqui di ritorno e il trasferimento CD2B. I modi 36–39 collaudano le singole sequenze, incluso il numero di telefono errato.

- [ ] Completare il percorso di C26A e il ritorno a C13A. I modi 38 e 39 verificano le tre visite al vaso, le due chiavi, l'apertura dell'armadio e l'invito.

- [ ] Verificare la dissolvenza rispetto all'originale, le risposte alternative e la resa visiva del sigillo. Il modo 133 verifica il percorso continuo C12B → C21B → C26B → C24B con l'invito raccolto a C19A. Il modo 44 verifica la soluzione di P22 e il trasferimento a C22B.

- [ ] Verificare durante una partita il ritorno alla mappa mentre è in corso la battuta in C22N0 e C26N0. Il modo 47 verifica le battute differite e le aree della mappa. Il modo 136 verifica il percorso da C24B a CD2C, con il sigillo, il colloquio che sblocca la piuma e l'ingresso in C22C con il dente raccolto a C16A.

- [ ] Confrontare la luce della torcia a C23C con l'eseguibile originale. I modi 136 e 137 verificano il percorso continuo da WP221ID attraverso CD2C, la raccolta e l'uso del disco, P21 e l'arrivo a C30A tramite CD3A.

- [ ] Verificare le diramazioni dei sogni e del fascicolo. I modi 138, 140 e 141 collegano il primo colloquio con Cassandra, le due visioni della vasca, Sullivan, Merylo e il museo di C41A. Il modo 49 verifica l'arrivo a C30A e il primo panorama. Il modo 51 predispone CIN3D2B e prova il libro di astrologia. Il modo 54 collauda il fascicolo di C31A e sblocca C40. Verificare le varianti del fascicolo dopo C32A, gli altri dialoghi e il ramo C41B. Il modo 56 verifica P35 e l'arrivo a C41A.

- [ ] Collaudare il resto dei sogni dalla partita. Il modo 138 riprende CD3A e verifica il colloquio iniziale, la trance, P27 e la sequenza dei pianeti fino a D04A. Il modo 57 verifica anche l'uscita da Saturno. Il modo 61 verifica le visioni della vasca, il secondo colloquio in C30B e l'arrivo a C41B/N4 con un oggetto predisposto. Restano le camminate laterali di D02A, la resa delle dissolvenze e dell'audio posizionale, il ramo D04B senza l'oggetto 131 e il ripristino durante i filmati fissi.
- [ ] Verificare i collegamenti da Winslow e dal fascicolo di C31A verso C33A e C34A. P29 apre le imposte con le risorse originali ed è verificato nei modi 142 e 143. Il modo 144 collauda interruttore, battiscopa, lettera e busta con AS3D4A predisposta. Il modo 145 verifica anche l'ingresso in CD3B con gli indizi ottenuti in partita. Restano le altre pagine e i rientri facoltativi da Winslow.

- [ ] Collaudare tutto il percorso nel museo e l'accesso a CD4. Il modo 58 copre C41A. Il modo 59 verifica i candelabri e l'oggetto 131 dopo CIN339B2. Il modo 61 arriva a N4 da D04B. Il modo 62 copre i due vani segreti fino a E02. Restano il percorso che sblocca CIN339B2, il confronto con l'originale e la ripresa in N5 da salvataggio.

- [ ] Collaudare il percorso da E02 alle tre porte di E03. Il modo 63 verifica l'ingresso da E02 dopo P38 e il modo 64 verifica P39 e la prima porta. I comandi 40 e 41 aprono P40 e P41 con i flag 236 e 237. Resta il confronto visivo delle interazioni di P39 e P40 con l'eseguibile originale.

- [ ] Collaudare il percorso continuo fino a E05. Il modo 66 verifica le tre porte e il ramo di errore di P41. Verificare la resa dei meccanismi nell'eseguibile originale e riprodurre le tre porte in una partita proveniente da E02.

- [ ] Il modo 66 verifica P41 e il trasferimento a E05. P42 viene avviato in E05 tramite il comando 42. Verificare la presentazione, la persistenza dei tre flag e la prosecuzione da E05 con torcia, esiti di sconfitta e finale.

- [ ] Collaudare da N1B il filmato di sconfitta e l'apertura verso E07, compresa la riapertura di P42 e il ripristino della torcia da un salvataggio in E05. Il modo 68 copre già la camminata, l'indizio e il primo azionamento dell'argano.

- [ ] Collaudare dal ramo di fuga di E05 tutte le diramazioni della cripta. I modi 69 e 70 verificano trappola e fuga fino a E07/N1. Verificare il ripristino della bussola e i percorsi verso ciascuna porta del tempio.

- [ ] Confrontare i cilindri P44 con il gioco originale. Il modo 73 verifica il percorso da E07 a E11, le quattro facce e la persistenza prima del trasferimento a E13. Restano le altre destinazioni della cripta e il finale.

- [ ] Confrontare P2 e gli inserti di E13 con il gioco originale. P2 usa le geometrie e le texture originali di RUNES.PL. Il modo 75 verifica la regola ciclica. La prova Windows --rune-solution completa i 24 trascinamenti col mouse. La proiezione usa focale, centro e distanza del PE italiano. Restano il confronto visivo dell’illuminazione e degli altri indizi nella cripta.

- [ ] Verificare le sequenze alternative, le anteprime dei pezzi e la resa di P59. I modi 92 e 173 completano la cassa con i 19 clic verificati sul PE italiano. Il modo 173 controlla il puntatore e le viste interne con il mouse. Il modo 163 prosegue verso Los Angeles con il flag 247 ottenuto nella partita continua. Il modo 86 verifica la sconfitta alla quarta apertura di una porta errata in T04D. Estendere il collaudo alle altre carrozze.
- [ ] Collaudare T01 → T03 → T02 → T03 in una partita continua, compresi il ritorno dal conduttore per prendere lo spago e le altre risposte digitabili. I modi 81–83 dividono la sequenza e verificano l'ingresso nell'ufficio vuoto e il ramo a tempo.
- [ ] Collaudare la spedizione standard e confrontare con l'originale la ricezione del pacco. I modi 164 e 165 hanno verificato in continuità il telefono, l'espresso, l'indagine sulle spedizioni, il museo, i colloqui con la polizia e il trasferimento di Lizzie fino a L08.
- [ ] Confrontare lo scorrimento della finestra di L11 con l'eseguibile originale. I modi 168 e 169 collegano L08, L09, L12, L14 e il ritorno all'albergo con il lasciapassare. Il modo 175 esercita le quattro viste di L11 con il mouse.
- [ ] Il modo 170 verifica in continuità L15–L18, Wellington, Alice, la raccolta del telegramma e l'urna. I modi 104–106 coprono gli stessi passaggi in prove separate. Il modo 107 verifica P67, la mappa nel bastone e la persistenza delle rotazioni. Il modo 119 verifica P68, il salvataggio parziale e il passaggio a entrambi i telegrammi. Restano il confronto visivo con l'originale e una soluzione integrale di P68 col mouse durante una partita continua.
- [ ] Il modo 171 verifica l'oculare e P73 nella partita continua e prosegue fino a L22. Il modo 109 prova i quadranti e il salvataggio, il modo 110 verifica il percorso del bersaglio dell'oculare. Restano il confronto visivo delle scale, i tempi di ripetizione dei quadranti, il trascinamento sull'oculare e la riproduzione dei filmati degli altri tre bersagli.
- [ ] Verificare a L20 tutte le combinazioni degli armadietti, l'apertura dei sei appunti con il mouse e il comportamento del timer durante i filmati. I modi 111 e 112 coprono il ritratto, il salvataggio, la sconfitta e la fuga a L21.
- [ ] Verificare la resa e il trascinamento reale di P76, nonché il giro dei dettagli e del proiettore di L21. Il modo 113 completa P76 e raggiunge L22.
- [ ] Confrontare con il PE i tempi e le aree interattive dei tre rami di sconfitta di P77. I modi 114–117 coprono gli esiti e il 172 ha vinto dal salvataggio .047 della partita continua. La prova Windows --finale-save ha spostato il mirino e vinto col mouse dal medesimo salvataggio, poi ha riprodotto CIN623 e riaperto il menu originale.
- [ ] Verificare le diramazioni e il ripristino degli interruttori del labirinto C35B. I modi 155 e 156 collaudano ventola e leve. Il modo 148 segue la via principale attraverso N27 fino a C37B. I modi 146 e 147 collaudano P32 e i modi 149 e 150 collaudano P34. Il modo 152 unisce C37B, Winslow, P34 e C39B. Il modo 153 verifica la grata e il museo. Resta il percorso continuo attraverso l'oggetto dei candelabri e il secondo sogno.

- [ ] Confrontare con l'eseguibile originale i rami del secondo sogno e la resa della sala segreta, compreso il ripristino in C41B/N5. Il modo 154 ha verificato il percorso continuo da C39B a E02 e il salvataggio .060 con l'oggetto dei candelabri ottenuto in partita.

- [ ] Confrontare con l'eseguibile originale i colori, la forma del cursore di testo e l'impaginazione del campo di risposta AGES anche nelle altre localizzazioni. I modi 166 e 167 verificano le risposte digitate a C06B e T02 con gli asset del gioco.

- [ ] Estendere il confronto dei punti cliccabili alle altre schermate documentali e alle altre edizioni del gioco. I dettagli AGES di scena usano l'origine (20,90) come nell'eseguibile italiano.
- [ ] Mostrare le 28 etichette originali assegnate alle scene interattive di C30A, C30B, E11, L05 e L14. Verificare anche sul desktop le etichette già collegate ai dettagli di C31A, L03 e L14 e confrontare le altre edizioni.

- [ ] Confrontare con l'eseguibile originale le varianti delle porte, dell'argano, dei cilindri e delle rune. I modi 157 e 158 verificano il percorso continuo da E02 a E14 e i salvataggi .059 e .058 senza predisporre indizi.

- [ ] Confrontare lo scorrimento e i limiti delle altre viste di tipo 4 con il codice nativo Windows. C06B/N6 usa le dimensioni originali e il modo 166 controlla la corrispondenza tra immagine e puntatore.

- [ ] Completare il treno da blackdahlia.055. I modi 159–161 hanno collegato E14, il baule di Collins, i sei vagoni, lo spago e l'ufficio del conduttore nella stessa partita. Verificare cabina di Winslow, cassa P59 e arrivo a Los Angeles col salvataggio ottenuto in partita.

- [ ] Verificare le varianti facoltative dei colloqui e dei bagagli. I modi 162 e 163 hanno collegato la cabina, il secondo colloquio, la cassa P59 e l'arrivo a Los Angeles a partire dal salvataggio ottenuto nella partita continua. Il primo percorso di Los Angeles riparte da blackdahlia.053.
