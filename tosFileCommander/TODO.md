# Feuille de route

Les jalons suivent le plan initial, calqué sur la qualité d'A2 File Cmd :
chaque fonction arrive avec ses tests hôtes, ses bancs NeoST et sa ligne dans
[docs/DATA-SAFETY.md](docs/DATA-SAFETY.md).

## J1 — le gestionnaire ✅ (0.1.0)

Panneaux, tri, marquage, copier/déplacer/renommer/supprimer/créer, attributs,
progression et ESC, souris, aide, préférences, erreurs critiques.

### Reste à faire pour clore J1 sur du vrai matériel

- ✅ **TOS d'Atari** : bancs passés sous TOS 1.00, 1.02, 1.04, 1.62 et 2.06 US
  (`NEOST_ROM=…`). Deux défauts d'avant le 1.04 corrigés (`Fdatime`).
- **Formatage 880 Ko** : proposé, mais toujours refusé. `Flopfmt` laisse trop
  d'intervalles pour 11 secteurs. Écrire la piste soi-même, ou retirer le choix.
- **Machine réelle** : un 520/1040 ST avec lecteur de disquette.
- **Un seul lecteur** : la copie à un lecteur est vérifiée dans NeoST
  (`--drive-b off`, `bench/disktools.py`). Le dialogue « Insert disk B: »
  reste vérifié par le code seulement : EmuTOS (comme Hatari) ne crée pas
  de lecteur logique B: avec un seul lecteur ; il faut un TOS d'Atari.
- **Redessin plein écran** : ~20 trames à 8 MHz. Dessiner deux cellules par
  mot de 16 bits et traiter les espaces à part devrait le diviser par deux.
- **Sélection par la souris** : glisser pour marquer une série.
- **Lancer un programme** (`.PRG`, `.TOS`, `.TTP`) depuis un panneau, et
  revenir à TOSFC ensuite.
- ✅ Archives LHA ouvertes comme des dossiers (J3).

## J2 — visionneuses et éditeur ✅ (0.2.0, 0.3.0)

Texte, 1st Word, hexadécimal, recherche ; Degas, Degas Elite, NEOchrome,
Spectrum 512 ; éditeur ; musique YM et SNDH en tâche de fond.

### Plus tard (hors du plan initial de J2)

- Images Tiny, IFF ILBM, palettes STE 4 bits ; copie d'écran.
- Effets spéciaux des YM4-YM6 (digidrums, voix SID).
- Lecture par fenêtres des fichiers plus grands que la mémoire libre (texte, édition).
- Musique pendant l'affichage Spectrum 512 : la routine garde le processeur,
  le morceau hoquette ; la routine pourrait appeler elle-même le lecteur
  pendant les lignes de bordure.
- Une vraie machine, pour tout J2 aussi
  (la routine Spectrum est réglée sur l'émulation de NeoST, fidèle à Hatari).

## J3 — images disque, archives, disquettes ✅ (0.4.0)

- ✅ `.ST` et `.MSA` ouvertes comme des dossiers en lecture seule (FAT12,
  pistes MSA compressées), extraction par la copie ordinaire.
- ✅ Archives LZH (`-lh0-`, `-lh5-`, niveaux 0 à 2), ZIP (stockés, deflate),
  ARC (méthodes 1 à 4, 8, 9) : CRC vérifié, noms ramenés en 8.3 sans doublon,
  conteneur modifié pendant l'ouverture → refus (`test_vfs`, `bench/archives.py`).
- ✅ Lire une disquette en image, écrire une image sur disquette, copier une
  disquette (un ou deux lecteurs), formater 9/10/11 secteurs, une ou deux
  faces : confirmation, cible affichée, disquette du programme protégée
  (`test_disk`, `bench/disktools.py`).
- Plus tard : écrire une disquette en `.MSA` compressé ; copie à un lecteur
  vérifiée dans NeoST (il faudrait changer de disquette en cours de banc) ;
  formatage 10/11 secteurs vérifié sur une vraie machine.
- Plus tard : archive dans une archive, LZH `-lh1-`/`-lh6-`/`-lh7-`, ZIP64,
  ZIP chiffrés (refusés proprement aujourd'hui : « Compression method not
  supported »).

## J4 — outils

Désassembleur 68000, CRC-32, recherche sur un volume, VERIFY, comparaison de
disques, vue de la FAT et des secteurs, UNDELETE FAT (`$E5`), TREE, SYNC,
IDENT — en plugins chargés par `Pexec`, avec un SDK.

## Version GEM — suite

- Essayer `TOSFCGEM.PRG` sous le bureau du TOS d'Atari (1.04, 2.06) et
  sous MultiTOS/MiNT : `AP_TERM`, fenêtre partagée avec d'autres programmes.
- Fenêtre redimensionnable (la grille sait déjà changer de nombre de
  lignes ; il faudrait la largeur aussi), et la 80ᵉ colonne entière (le
  cadre de la fenêtre en cache deux points).
- Boîtes de dialogue en vrais objets GEM (`form_do`), sélecteur de fichiers.
- Place sur la disquette 360 Ko pour la version GEM.

## Côté NeoST (à signaler dans son TODO)

- ✅ **Disquette formatée en 800 Ko perdue à l'éjection** : corrigé par NeoST le
  2026-12-19, à publier ([lettre](../docs/LETTRE-NEOST.md)). `disktools.py`
  éjecte et remet désormais la disquette avant de conclure.

### Livré par NeoST le 2026-10-01 (commits `31c814a`, `496569c`) — exploité

- **Appel GEMDOS du disque hôte rejoué après une interruption** : corrigé.
  L'opcode magique de la cartouche était traité avant que le CPU prenne une
  interruption en attente, puis rejoué au retour (`Fread` servi deux fois).
  `bench/repro/gemdos_double_read.py` est exact dans les deux modes,
  `bench/disktools.py` repasse. Le défaut `--fastfdc` signalé le 2026-09-23
  (`bench/repro/fastfdc_format.py`) avait la même cause : il ne se produit
  plus, même avec le TOSFC 0.4.0 qui le déclenchait. `disktools.py` reste au
  rythme réel du FDC, le plus proche du matériel.
- **`insert A|B FICHIER` / `eject`** au serveur (`NeoST.insert` dans
  `bench/neost.py`) : la copie à un seul lecteur est jouée dans
  `disktools.py`. Après un `insert`, laisser au moins 40 trames avant que
  TOSFC touche le lecteur (le TOS ne voit le changement qu'à sa vérification
  suivante) ; deux disquettes d'un même test doivent avoir des numéros de
  série différents.
- **`--drive-b off`** : un seul lecteur, `_nflops = 1`.

### Livré par NeoST le 2026-09-23 (commit `c70dc1b`) — exploité

- **Identité de build** : `bench/neost.py` compare le `commit` de
  `neost-headless --version` à `git -C ../../neost rev-parse --short=12 HEAD` et
  refuse un binaire périmé (`NEOST_ANY_BUILD=1` pour passer outre). C'est un
  binaire périmé qui avait fait échouer `bench/archives.py` (Fclose → EIHNDL).
- **Trace GEMDOS avec résultat** (`NEOST_GEMDOS_TRACE=1`, sortie dans
  `$BENCH_LOG`) : à utiliser tel quel pour tout souci de handle.
- **`disks/diskA.st` de NeoST** : les bancs ne lisent jamais `neost.cfg`
  (pas de `--from-cfg`) ; pour lancer l'interface de NeoST à la main, ne
  monter que des copies jetables de nos disquettes, en A: comme en B:.
