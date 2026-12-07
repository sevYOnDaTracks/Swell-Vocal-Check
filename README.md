# Swell Vocal Check 0.1.0

Plugin d'analyse de voix lead en temps réel, à placer en dernier sur la chaîne voix. Il compare ta voix traitée à une référence (ta propre lead mixée, ou un panel de leads du même style) sur quatre lignes : **EQ** (couleur), **DYN** (dynamique), **S** (sibilance) et **SAT** (saturation / écrêtage). L'audio ressort identique au bit près.

VST3 + Audio Unit, macOS Apple Silicon (arm64), JUCE 8.0.10. Identifiants : `Swel` / `Svck`, bundle `fr.swell-audio.vocalcheck`.

![Swell Vocal Check, 100 %, avec de l'audio](docs/images/vocal-check-100.png)

## Utilisation

1. Charge Swell Vocal Check en dernier sur la piste voix dans FL Studio.
2. Glisse un WAV ou un AIFF de lead mixée sur la fenêtre (ou clique sur **Importer**). Le fichier rejoint la référence choisie en haut (« Ma référence » par défaut) et il est analysé en arrière-plan, avec le même moteur que le signal en direct.
3. Lance la lecture. Les lignes s'allument dès qu'il y a assez de voix : quelques syllabes pour EQ, une phrase complète pour DYN, trois S pour S.

Clique sur une ligne pour voir toutes ses mesures face à la référence. Les fichiers, leurs infos et la gestion des panels sont dans **Importer** (ou dans « Gérer les références… » du sélecteur).

## L'écran (1040 × 585 ; zoom 75 / 100 / 125 %)

- **En-tête** : logo Swell, sélecteur de référence avec flèches, bouton Importer, roue crantée (réinitialiser la mesure, références, version), zoom.
- **Quatre lignes** : une plage de référence discrète (ardoise) avec un repère « RÉF. », un curseur pour ta voix (cyan dans la plage, ambre en dehors, atténué pendant une pause), un marqueur rapide (S sur la ligne S, PIC ou CLIP sur SAT, PIC sur DYN pour une pointe isolée) et deux lignes de lecture à droite.
- **Ligne de conseil** : au plus un conseil à la fois, ou l'état (« En pause », « Rien à signaler », « Ajouter une référence »).
- **Historique** : les 16 dernières secondes. Le niveau de ta voix apparaît en fond, avec les évènements sur trois couloirs (S, SAT, DYN). Au survol d'un évènement : la mesure, son unité et le moment (position du morceau dans FL Studio quand la lecture tourne).

| 75 % | Détails EQ | Références |
|---|---|---|
| ![75 %](docs/images/vocal-check-75.png) | ![Détails EQ](docs/images/vocal-check-details-eq.png) | ![Références](docs/images/vocal-check-references.png) |

## Ce que mesure chaque ligne

Toutes les mesures se font sur le signal reçu, sans compensation. Les niveaux absolus (crête, true peak, plateaux) sont lus sur le signal d'origine. Les mesures de timbre sont relatives, donc un mouvement de fader ne les change pas.

- **EQ** : sur les voyelles chantées ou rappées, le niveau de cinq bandes rapporté à leur moyenne. Les bandes : corps 100–250 Hz, bas-médium 250–700 Hz, médium 0,7–2 kHz, présence 2–6 kHz, air 6–16 kHz. La ligne affiche la pente (présence + air) − (corps + bas-médium). La moyenne glisse sur environ 4 s de voix.
- **DYN** : écart crête / niveau moyen par phrase (95ᵉ centile des crêtes de 11 ms), variation des crêtes de syllabes, part du temps proche du maximum, écarts entre phrases. Une pointe isolée (4 dB au-dessus des crêtes habituelles) est un évènement à part, elle ne compte pas comme voix dense. Le ratio, le seuil et la réduction de gain du compresseur en amont restent inconnus.
- **S** : bouffées d'énergie 4,5–11 kHz qui dépassent les aigus des voyelles voisines. Pour chaque S : sa proéminence face aux voyelles, sa durée et sa bande dominante (fréquence réellement mesurée). La ligne affiche la médiane des 8 derniers S. Une voix globalement brillante peut rester dans la plage, puisque le S est comparé aux aigus de ses propres voyelles.
- **SAT** : trois observations séparées.
  - Crête et true peak : interpolation × 4, maintien 3 s.
  - Plateaux d'écrêtage : échantillons identiques consécutifs. Le verdict est « probable » seulement quand au moins 4 plateaux partagent le même niveau en haut du signal ; quelques plateaux isolés donnent « indéterminé ».
  - Grain estimé : crête de l'onde à l'intérieur des voyelles, les sommets aplatis donnant plus de grain.

  Une crête proche de 0 dBFS n'est jamais présentée comme une distorsion.

**Deux vitesses.** Les marqueurs rapides s'allument sur le S ou la crête au moment où tu l'entends. Les curseurs résument plusieurs phrases. Un état ne change qu'après 1 s hors plage (1,5 s pour revenir dans la plage), compté sur la voix active seulement. Silence et respirations suspendent tout.

## Références et panels

- Cinq panels au départ : « Ma référence », « R&B · Lead intime », « Afro · Lead mélodique », « Rap · Lead dense », « Pop · Lead produite ». R&B, Rap et Pop arrivent avec des références Swell mesurées sur des sample packs achetés (mesures seulement, voir « Limites observées »). « Ma référence » et Afro sont vides : tant qu'un panel est vide, l'écran affiche « Ajouter une référence ». Tes imports s'ajoutent aux références livrées.
- Pour chaque source, tu peux renseigner : genre, intention, artiste ou session, année, provenance, origine, et la présence de reverb, delay ou doublages.
- Une source dont l'origine est « extraite d'un morceau par IA » reste listée mais ne compte jamais dans les plages.
- **Une source = une voix** : un fichier de 4 min pèse autant qu'un extrait de 20 s.
- **La plage** couvre à la fois l'écart entre les sources (± demi-tolérance) et la variation naturelle d'une phrase à l'autre dans chaque prise (10ᵉ–90ᵉ centile des indicateurs, relevés toutes les 2 s de voix). Avec une seule source, c'est donc la variation de ta référence d'une phrase à l'autre.
- Les détails affichent le nombre de sources et leur période (années renseignées).
- La bibliothèque est enregistrée dans `~/Library/Application Support/Swell-audio/Swell Vocal Check/References.xml`. Une session FL garde aussi la référence choisie et ses mesures : elle se rouvre même si ce fichier ou le WAV a disparu, et la source est alors marquée « fichier introuvable (mesures conservées) ».
- Idéal pour une référence : lead studio exportée seule, après EQ, compression, de-essing et saturation, sans les backs ni les retours d'effets.

## Architecture

- **Thread audio** : ne modifie pas le buffer. Il copie les échantillons dans une FIFO sans verrou et note la position de lecture de l'hôte.
- **Thread d'analyse** : moteur de mesure, comparaison et hystérésis, publication 20 fois par seconde.
- **Pool d'import** : lecture et analyse des WAV / AIFF (même classe `vc::VocalEngine`).
- **Interface** : lit les résultats à 30 Hz. Interface fermée, fichier en cours d'analyse : l'audio passe toujours tel quel.
- **Sources** : `Source/engine/VocalEngine.*` (mesures), `Reference.*` (sources, panels, plages, bibliothèque, analyse de fichier), `Judge.*` (comparaison, hystérésis, conseil), `Source/ui/*` (lignes, historique, panneaux), `Source/ui/SwellNavyUi.h` (kit navy commun à la gamme).

## Tests réellement exécutés (7 décembre 2026)

| Test | Résultat |
|---|---|
| `SwellVocalCheckTests` : moteur sur ta prise (renders FL « LEAD VOCAL (consolidated) » _17 à _22, 93,3 s, micro non identifié) et 9 variantes contrôlées, silence, bruit, true peak, processeur, rappel de session | 66 / 66 — `docs/test-report-engine.txt` |
| `SwellVocalCheckHostTest` : VST3 et AU construits, chargés dans un hôte JUCE ; annulation entrée − sortie = 0 en mono et stéréo à 44,1 / 48 / 96 kHz, latence 0, état restauré à l'identique, ouverture / fermeture de l'éditeur | 28 / 28 — `docs/test-report-host.txt` |
| `auval -v aufx Svck Swel` | AU VALIDATION SUCCEEDED — `docs/auval.txt` |
| pluginval, sévérité 10, VST3 et AU | SUCCESS / SUCCESS (AU : 1 avertissement côté hôte, « Current program is -1 ») — `docs/pluginval-*.txt` |
| Captures avec de l'audio : référence = prises _17 à _19 importées, voix = prises _20 à _22 avec +4 dB d'aigus | `docs/images/` |

Variantes contrôlées (écart par rapport à la prise d'origine, extrait du rapport) :

| Variante | Pente EQ | Bas-méd. | Crête/moyen | S | Grain (crête onde) | Verdict écrêtage |
|---|---|---|---|---|---|---|
| Gain −6 dB / −12 dB | 0,00 | 0,00 | 0,00 | 0,00 | 0,00 | indéterminé (comme l'original) |
| Bosse +6 dB à 400 Hz | −2,91 | +2,79 | −0,36 | −0,02 | −0,50 | aucun |
| Aigus +4 dB à 5 kHz | +2,05 | −0,81 | +0,17 | +0,70 | +0,12 | aucun |
| Compression 8:1, 1 / 50 ms | −0,54 | −0,03 | −1,90 | +8,07 | −0,32 | indéterminé |
| S accentués +8 dB | +0,08 | −0,04 | −0,09 | +7,24 | 0,00 | indéterminé |
| De-esser −8 dB | −0,03 | 0,00 | +0,01 | −4,16 | −0,01 | indéterminé |
| Saturation tanh | −0,41 | +0,03 | −5,35 | +3,38 | −2,40 | indéterminé |
| Écrêtage (+9 dB dans −1 dBFS) | +0,21 | −0,08 | −5,08 | +1,81 | −1,88 | **probable** |

Avec la prise comme référence unique, le comparateur donne :

- la prise contre elle-même : les quatre lignes dans la plage ;
- aigus +4 dB : le curseur EQ va vers le brillant (+1,9 dB), la ligne S n'est pas signalée ;
- de-esser : la ligne S passe « S plus doux », EQ reste dans la plage ;
- volume −10 dB : diagnostic EQ identique, crête −10 dB ;
- refrain de 16 s bouclé avec +6 dB d'aigus : EQ « plus brillante ».

### Pour reconstruire

```bash
cmake -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DSWELL_COPY_AFTER_BUILD=OFF
cmake --build build -j10
./build/SwellVocalCheckTests_artefacts/Release/SwellVocalCheckTests "$HOME/Documents/Image-Line/FL Studio/Audio/Rendered" docs/test-report-engine.txt
./build/SwellVocalCheckHostTest_artefacts/Release/SwellVocalCheckHostTest ~/Library/Audio/Plug-Ins/VST3/"Swell Vocal Check.vst3" ~/Library/Audio/Plug-Ins/Components/"Swell Vocal Check.component" docs/test-report-host.txt
./build/SwellVocalCheckUISnapshot_artefacts/Release/SwellVocalCheckUISnapshot "$HOME/Documents/Image-Line/FL Studio/Audio/Rendered" docs/images
```

Les tests et les captures écrivent leur bibliothèque et leurs préférences dans le dossier temporaire du système, puis les effacent.

## Limites observées

- **Panels de genre livrés (mesures seulement, aucun audio dans le plugin)** : mesurés avec le même moteur sur les packs achetés dans `Acapella For Swell` (`Resources/factory/` : XML, manifeste, rapport ; reconstruits avec `SwellVocalCheckRefTool`, puis `Source/engine/FactoryPanels.inc` régénéré).
  - *R&B · Lead intime*, 4 sources : Cymatics DREAMS « With You » et « Mind » (leads sèches), Cymatics Scorpio hooks lents, Vickysoul « Lights Down Low ».
  - *Rap · Lead dense*, 5 sources : Cymatics VYPR (2 dossiers de phrases rap), Cymatics POLARITY « Kingpin », « Zoom », « Desires ».
  - *Pop · Lead produite*, 31 sources : Monster Killer Acapellas 4 (8 titres, stems lead), DABRO (10 titres), Iconical 1 et 2 (7 titres), Tamra Keenan (3), Vickysoul (3).
  - *Afro · Lead mélodique* reste vide : aucune lead Afro dans les packs.
  - Leads seules, sans chœurs, ad-libs ni doublages. Version sèche quand le pack en a une, car le plugin se place en insert, avant la réverbe. Les mesures ont montré que les « dry » de ces packs sont déjà traitées : elles ne diffèrent des « wet » que par la réverbe.
  - Écartés : LifeStyleDidIt Breathe (phrases filtrées, Air −44 dB, aucun S). Laniakea (voix sèches sans version wet pour vérifier qu'elles sont traitées). Tamra Keenan « I Want Your Soul » (voix filtrée, aucun S). Iconical « Going Underground » (pas de lead identifiable).
  - Plage d'un panel : jusqu'à 7 sources, elle couvre toutes les sources ; à partir de 8, les 80 % centraux (10e–90e percentile), pour qu'une source atypique n'élargisse pas tout le panel. Chaque source compte toujours pour une voix.
  - Ce sont des leads de sample packs, pas des titres commerciaux. Aucune année : pas de période affichée.
  - Une source livrée retirée reste retirée. Les sources livrées ne sont pas écrites dans `References.xml`, donc une mise à jour du plugin les rafraîchit.
  - Ta prise (_17.._22) : tilt −24,1, en bas de la plage R&B (−23,8 à −8,6), plus sombre que le Rap et la Pop (−13,6 à 6,6). Écart entre syllabes 3,8 : plus constant que le R&B, dans les plages Rap et Pop. Grain 7,9 et contraste des S 13,7 : dans les plages R&B et Pop.
- **Grain** : c'est une estimation (crête de l'onde sur les voyelles). Une forte EQ la déplace un peu (−0,5 dB pour +6 dB à 400 Hz), ce qui reste dans la plage de ta prise. Une compression rapide la touche aussi légèrement.
- **Écrêtage** : ta prise d'origine culmine à −0,2 dBFS et contient quelques plateaux isolés, d'où « indéterminé », jamais « probable ». La saturation douce (tanh) n'est pas classée comme écrêtage.
- **Compression** : elle fait aussi monter le contraste des S (+8 dB sur la variante 8:1). C'est un effet réel, mais la ligne S peut s'allumer après un compresseur appuyé.
- **Moments de l'historique** : la position du morceau est exacte en lecture continue. Autour d'un retour de boucle, elle peut se tromper d'environ 50 ms.
- Licence Swell (slug `swell-vocal-check`) : sans licence activée, le plugin rend du silence. Builds Windows (VST3) et Mac universel (VST3 + AU) par GitHub Actions (`.github/workflows/build.yml`). Le plugin n'est pas notarisé par Apple.
