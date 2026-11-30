# Sviluppo rimanente

- [ ] Completare il runtime AGES per gli altri contesti di chiamata, gli eventi e i comandi ancora privi di semantica. Sono verificati l'apertura, gli ingressi della prima mappa, il trasferimento C02A → CD1B → C09B in presenza dei prerequisiti e i primi dialoghi e cammini della biblioteca. Ricostruire l'invocazione di WMAP2.AEX e i passaggi di Helen fino a HS109ID.
- [ ] Completare la presentazione dell'apertura. Applicare la componente verticale di `NEXTNODE` e i sottotitoli, confrontare palette, audio e orientamento con l'originale e implementare il ramo `desk_note`. Estendere gli ingressi e i trasferimenti AGES oltre i due panorami dell'ufficio, completare l'ispezione dei dettagli e gli eventi al ritorno in `C01A/N1`.
- [ ] Ricostruire le condizioni e la progressione di tutti i capitoli, inclusi i percorsi alternativi, i blocchi e il finale.
- [ ] Confrontare orientamento di ingresso, proiezione, camera, input, puntatori, aree interattive e transizioni con l'originale.
- [ ] Implementare inventario, ispezione, raccolta, uso degli oggetti e tutte le interazioni.
- [ ] Completare le interazioni all'interno dei cassetti animati oltre l'articolo e le note naziste. Il cassetto della pistola usa il pacchetto P0 e il flag 100. Verificare l'intera sequenza dalla selezione alla chiusura del secondo dettaglio. Supportare l'inventario, la raccolta dei documenti e la ripresa generale dei gestori chiamanti.
- [ ] Collaudare il passaggio tramite `desk_note` senza inizializzare i flag artificialmente. La prova 19 parte con il flag 100 del cassetto, il 102 dell'album, il 105 del dialogo di Sullivan e la scena telefonica JP102PH già soddisfatti.
- [ ] Estendere i puntatori AGES dai documenti agli altri dettagli e ai panorami. Le note naziste e Pensky hanno puntatori di uscita e navigazione, inclusa l'animazione; la raccolta resta da implementare.
- [ ] Estendere la gestione dei dialoghi AGES. Il panorama supporta le chiamate a sottomenu e dettagli, il ramo C05A che sblocca C06A, i due argomenti e il filmato alternativo di N1 e il dialogo esauribile di N3. Restano da verificare le altre risposte, le chiamate da altri contesti e la resa originale delle scelte e dei sottotitoli.
- [ ] Applicare NOTEBOOK negli altri contesti AGES e includere le note nei salvataggi. La prova 12 verifica la scelta del fascicolo nel gestore di Sullivan, la registrazione dell'invito e il controllo originale contro i duplicati.
- [ ] Estendere la mappa dalla terza variante in poi e implementare i percorsi speciali dei flag 256 e 257. Le prime due varianti usano la geografia DISKGEOG.DEF. Confrontare con l'originale la composizione delle foto aggiuntive e l'illuminazione delle aree selezionate.
- [ ] Implementare e collaudare tutti gli enigmi, incluse soluzioni, errori, reset e stato persistente.
- [ ] Confrontare l'enigma P8 con l'originale. Il tavolo mostra i 61 frammenti mobili e le 30 maschere rosse, con coordinate condivise e persistenti. Verificare la resa cromatica, l'interazione con tutti i frammenti e il percorso naturale che sblocca il tavolo e usa l'indizio nella storia.
- [ ] Integrare filmati, musica, audio di scena, effetti e le relative transizioni nella progressione.
- [ ] Completare il menu e il flusso di gioco normale. I salvataggi ScummVM ripristinano stato AGES, panorama, taccuino, musica e ambiente. Verificare i comandi da interfaccia, il salvataggio d'emergenza e la persistenza delle future interazioni e dell'inventario.
- [ ] Implementare e verificare vittoria, sconfitta e game over, inclusa la possibilità di riprendere.
- [ ] Verificare il rilevamento e l'avvio sui layout originali disponibili senza preparazione manuale, incluse varianti e immagini disco ove presenti.
- [ ] Ripetere un collaudo completo dall'apertura ai titoli di coda e documentare la copertura dei rami, delle soluzioni degli enigmi e dei salvataggi. Correggere ogni bug bloccante emerso.
