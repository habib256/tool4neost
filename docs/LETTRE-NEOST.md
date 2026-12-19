# Lettre de correction pour NeoST

Objet : une disquette formatée en 800 Ko perd ses fichiers à l'éjection
Date : 19 décembre 2026
Version essayée : NeoST 0.7.9, commit `bbc2b35674da+2cf919df`. `src/io/Fdc.cpp`
est identique dans la tête de `main` (`f988cb500`).

> **Répondu et corrigé le 19 décembre 2026.** NeoST a reproduit la perte et
> l'a corrigée dans son arbre de travail, au-dessus de `f988cb500` ; la
> correction reste à publier. Vérifié ici sous EmuTOS et sous TOS 1.04 et
> 2.06 : `nothing lost`, image hôte de 819 200 octets. Réponse complète :
> `docs/LETTRE-TOOL4NEOST.md` dans le dépôt NeoST.

Bonjour,

Les bancs de TOS File Cmd ont mis au jour un défaut de NeoST qui fait perdre
des fichiers, et deux points de documentation à reprendre.

## 1. Fichiers perdus après un formatage à 10 secteurs · grave

**Constat.** On formate en 800 Ko (80 pistes, 2 faces, 10 secteurs) une
disquette montée depuis une image `.st` de 720 Ko. On y copie un fichier.
L'Atari ne reçoit aucune erreur et relit le fichier à l'identique. On éjecte la
disquette, on la remet : le fichier a disparu et l'ancien contenu est revenu.
Le fichier `.st` de l'hôte n'a pas changé d'un octet.

| Format | Copie relue par l'Atari | Après éjection et remise | Fichier hôte |
| --- | --- | --- | --- |
| 720 Ko (témoin) | correcte | `PAYLOAD.TXT` présent | écrit |
| 800 Ko | correcte | `PAYLOAD.TXT` absent, anciens fichiers revenus | inchangé |

Même résultat sous EmuTOS 192 Ko US et sous TOS 1.04 US, en ST 1 Mo, au rythme
réel du FDC.

**Reproduire**, NeoST étant construit à côté de tool4neost :

```sh
cd tool4neost/tosFileCommander
make disk
python3 bench/repro/format_800k_lost.py     # sort avec 1 tant que le défaut est là
```

`NEOST_ROM=/chemin/tos104us.img` choisit un autre TOS.

**Cause, lue dans le code.** `Fdc::writeTrackBuffer` compare chaque piste à la
géométrie de l'image montée. Avec 10 secteurs au lieu de 9, elle passe par
`nonStandard()` puis `stOverrideFromBuffer`, qui garde la piste dans
`FloppyDisk::stOverride`. Les écritures de secteurs suivantes y vont aussi. Rien
n'atteint `writeBack`, et la table est vidée quand l'image change.

Garder ces pistes en mémoire est un choix voulu, consigné dans
`HATARI_DIVERGENCES.md` (« WRITE TRACK `.ST`, emplacement des ID »), et il est
juste pour une piste isolée hors norme. Il ne convient pas quand toute la
disquette prend une autre géométrie régulière : une image `.st` de 819 200
octets la représente très bien.

L'avertissement ne suffit pas à protéger l'utilisateur. Il n'apparaît que dans
le journal, une seule fois par processus (`static bool warned`). Il dit « kept
in memory (a .st image cannot store it) », sans annoncer la perte.

**Correction proposée.**

1. Quand `stOverride` couvre toutes les pistes et toutes les faces, et que
   chacune porte les secteurs 1 à n, sains, de 512 octets, avec le même n et
   des ID conformes à la tête et à la face : reconstruire `image` avec cette
   géométrie, vider `stOverride`, puis remplacer le fichier hôte de façon
   atomique, comme pour un `.msa`. Les écritures suivantes reprennent alors le
   chemin ordinaire.
2. Dans les autres cas, avertir dans l'interface à l'éjection, au changement
   d'image et en quittant, tant que des pistes n'existent qu'en mémoire.
3. Respecter `--disk-ro` et les images protégées, comme `writeBack`.

Points à surveiller : TOSFC formate la piste 0 en dernier, donc la géométrie
n'est complète qu'à la fin ; un `.msa` doit être réencodé avec le nouveau nombre
de secteurs ; le retour arrière et les états sauvegardés portent `stOverride`.

**Critère d'acceptation.** `format_800k_lost.py` affiche `nothing lost`, le
fichier hôte fait 819 200 octets, et le test F de STE_Test v1.9 (secteurs 10 à
18 sur la piste 79), qui a motivé `stOverride`, passe toujours.

## 2. `IMPLEMENTED.md` contredit le code · documentation

La section « WRITE TRACK (formatage) sur image .ST » annonce pour une géométrie
non standard « LOST_DATA sans rien écrire ». `HATARI_DIVERGENCES.md` et le code
disent l'inverse depuis octobre : la piste est gardée en mémoire et la commande
réussit. Le formatage en 800 Ko réussit bien dans nos essais. La section est à
réécrire avec la correction du point 1.

## 3. Hauteur des captures PAL · documentation

Depuis `1a9e4287f`, une capture à 50 Hz en basse résolution compte 285 lignes au
lieu de 276, avec neuf lignes de fond au-dessus de l'image. C'est voulu et
appuyé sur une mesure OSSC : **ce n'est pas un défaut**. `SERVER.md` n'en dit
rien à la commande `shot`, et ce changement a fait échouer trois contrôles chez
nous. Une ligne suffirait : image de 320 × 200 à partir de x = 48 et
y = hauteur − 247, soit 38 à 50 Hz et 29 à 60 Hz.

## Ce que nous ne signalons pas comme des erreurs

- **880 Ko refusé.** Avec les intervalles de `Flopfmt`, 11 secteurs demandent
  plus de 6 700 octets, pour une piste d'environ 6 250. Le refus est cohérent.
- **Lecteur vide.** Les TOS d'Atari essayés rendent « Seek error » (−6) là où
  EmuTOS rend « Drive not ready » (−2). Nous n'avons pas de mesure sur une
  vraie machine pour trancher.
- **Date des fichiers sous TOS 1.00 et 1.02.** `Fdatime` y renvoie une valeur
  inattendue et `Fclose` y remplace la date d'un fichier écrit. Le code de ces
  ROM s'exécute tel quel sur une disquette : le défaut était dans TOSFC, qui est
  corrigé.

Merci pour NeoST : c'est en y lançant les TOS d'origine que ces deux défauts de
TOSFC sont apparus.

Pour tool4neost, d'après les bancs de TOS File Cmd
