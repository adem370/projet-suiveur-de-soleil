# Solar Tracker — Suiveur solaire 2 axes avec dashboard web

Système embarqué autour d'un **Arduino UNO** qui oriente automatiquement un panneau solaire sur deux axes, pilote une pompe selon la température et expose une supervision complète dans un **dashboard web temps réel** (Flask + SQLite).

Le projet se présente en trois briques :

- **Firmware Arduino** : suivi solaire par 4 LDR, mesure des tensions et du courant, sécurité et commandes série.
- **Serveur Python (Flask)** : lit la télémétrie série, calcule les indicateurs, journalise en base et sert l'API.
- **Dashboard web** : visualisation temps réel, historique, graphiques, alertes et commandes manuelles.

---

## 1. Objectifs

- Orienter un panneau solaire vers la source lumineuse la plus intense (2 axes : azimut et inclinaison).
- Surveiller la tension du panneau, la tension de la batterie et la consommation de la pompe.
- Piloter automatiquement la pompe à partir de la température ambiante.
- Fournir un historique et une interface de supervision accessibles depuis un navigateur.
- Rester simple à démontrer : un mode simulation (`--demo`) fonctionne sans matériel.

---

## 2. Schéma d'ensemble

```text
                         +--> Diviseur (47k / 10k) -------------------> A4 (tension panneau)
                         |
Panneau 12 V --> Chargeur +--> Batterie 2S (6 V max) --+--> Relais --> Pompe
                                                       |        ^ via INA219 (VIN+ / VIN-)
                                                       |
                                                       +--> Diviseur (4,7k / 10k) --> A5 (tension batterie)
                                                       |
                                                       +--> Buck 5 V (>= 1 A) --> Arduino UNO
                                                                                   Servos (D9 / D10)
                                                                                   INA219 (D7 / D8, I2C logiciel)
                                                                                   DHT11 (D2)
                                                                                   Module relais (D6)
4 LDR (HG / HD / BG / BD) --> A0 / A1 / A2 / A3 --> Arduino UNO --> USB série 115200
                                                                        |
                                                             app.py (Flask + SQLite)
                                                                        |
                                                             Navigateur : http://localhost:5000
```

---

## 3. Fonctionnalités

### Suivi solaire
- Lecture de 4 LDR (haut-gauche, haut-droite, bas-gauche, bas-droite) avec lissage.
- Commande proportionnelle à deux vitesses : saut rapide en cas de fort déséquilibre, réglage fin proche de la cible.
- Détection jour/nuit avec hystérésis et retour à la position de repos la nuit.
- Étalonnage des 4 LDR (valeurs uniformisées sous une lumière homogène), sauvegardé en EEPROM.
- Limites logicielles des servos pour protéger la mécanique.

### Mesures et sécurité
- Mesure de la tension panneau et de la tension batterie avec correction par la tension d'alimentation réelle de l'Arduino (`readVcc()`).
- Lecture de la tension et du courant de la pompe par INA219 (I2C logiciel).
- Température et humidité par DHT11.
- Commande de la pompe par module relais, avec diode de roue libre, et logique de relais configurable.
- Coupure de la pompe au démarrage.

### Supervision
- Télémétrie JSON envoyée chaque seconde par l'Arduino.
- Dashboard actualisé toutes les secondes : cartes panneau, batterie, pompe, environnement, LDR, alertes.
- Historique SQLite (une mesure toutes les 5 s) et graphiques sur les 30 dernières minutes.
- Alertes automatiques (batterie faible, température élevée, absence de soleil, incohérence panneau/LDR).
- Commandes manuelles depuis le navigateur : mode auto, pompe, seuil de température, angles des servos, étalonnage.
- Export de l'historique au format CSV.
- Mode démo intégré pour les présentations sans matériel.

---

## 4. Architecture logicielle

| Fichier | Rôle |
|---|---|
| `Arduino/SolarTracker/SolarTracker.ino` | Firmware Arduino : acquisition, régulation, sécurité, protocole série. |
| `app.py` | Serveur Flask, lecture série, calculs, API REST, journalisation SQLite. |
| `templates/index.html` | Dashboard web (HTML/CSS/JS + Chart.js via CDN). |
| `solar.db` | Base SQLite créée automatiquement (table `log2`). |
| `requirements.txt` | Dépendances Python (Flask, pyserial). |
| `README.md` | Documentation du projet et guide d'installation. |
| `PRESENTATION.md` | Plan de présentation orale et support de diapositives. |

### Flux de données

1. L'Arduino exécute la boucle de suivi et envoie une ligne JSON sur la liaison série (115200 bauds) toutes les secondes.
2. `app.py` lit ces lignes, valide le JSON et enrichit la mesure : puissance pompe, état de charge, pourcentage batterie, énergie cumulée, alertes.
3. Un thread de journalisation écrit la mesure en base toutes les 5 secondes.
4. Le navigateur interroge `/api/data` chaque seconde et `/api/history?minutes=30` toutes les 10 secondes.
5. Les commandes du dashboard sont envoyées en `POST /api/command`, puis transmises à l'Arduino sur la liaison série.

### Exemple de télémétrie série

```json
{"pv_v":17.20,"ld_v":5.00,"ld_i":180,"bat":5.80,"t":28.5,"h":55.0,
 "ldr":[700,710,690,705],"pan":120,"tilt":60,"auto":1,"pump":1,"pauto":1}
```

Champs ajoutés côté serveur : `ld_p` (W), `soc` (%), `charging`, `e_load` (Wh), `alerts`, `connected`, `ts`.

---

## 5. Matériel nécessaire

- Arduino UNO
- Panneau solaire 12 V
- 4 modules LDR
- 2 servos (azimut et inclinaison)
- 1 module INA219 (mesure pompe, adresse 0x40)
- 1 capteur DHT11
- 2 batteries en série (6 V max) et un chargeur adapté
- 1 convertisseur buck 5 V (>= 1 A)
- 1 pompe alimentée directement par la batterie
- 1 module relais 5 V, 1 voie
- 1 diode 1N4007
- Résistances : 47 kΩ, 4,7 kΩ, 10 kΩ (x2)
- Condensateurs : 100 nF (x2) et 470 µF
- Fils, plaque d'essai ou circuit imprimé, support mécanique pour le panneau

---

## 6. Câblage

### Broches Arduino

| Élément | Broche |
|---|---|
| LDR haut-gauche / haut-droite / bas-gauche / bas-droite (sortie AO) | A0 / A1 / A2 / A3 |
| Diviseur tension panneau (point milieu) | A4 |
| Diviseur tension batterie (point milieu) | A5 |
| INA219 SDA / SCL (I2C logiciel) | D7 / D8 |
| DHT11 data (avec 10 kΩ vers 5 V) | D2 |
| Module relais pompe (entrée IN) | D6 |
| Servo azimut | D9 |
| Servo inclinaison | D10 |

### Détails des montages

- **Diviseur panneau** : Panneau+ → 47 kΩ → point milieu (A4) → 10 kΩ → GND. Rapport 5,7. Ajouter 100 nF entre A4 et GND. Une tension Voc de 22 V donne environ 3,9 V sur A4.
- **Diviseur batterie** : Batterie+ → 4,7 kΩ → point milieu (A5) → 10 kΩ → GND. Rapport 1,47 → 6 V donne environ 4,08 V. Ajouter 100 nF entre A5 et GND.
- **Règle de sécurité** : tension maximale / rapport < 5 V sur chaque entrée analogique.
- **Chaîne pompe** : Batterie+ → INA219 VIN+ → VIN- → relais COM → relais NO → pompe+ ; pompe- → Batterie-. L'INA219 est alimentée en 5 V. La pompe est alimentée directement par la batterie, pas par l'Arduino.
- **Diode** : 1N4007 en inverse aux bornes de la pompe (bande côté +).
- **Masse commune** partout.
- **Servos** alimentés par le buck 5 V avec un condensateur de 470 µF.
- **Relais** : si le relais colle quand il devrait être coupé (ou l'inverse), mettre `RELAY_ACTIVE_LOW` à `0` dans le sketch.

Chaîne d'énergie : Panneau → chargeur → batterie → (relais) → pompe ; batterie → buck 5 V → Arduino, servos.

---

## 7. Installation et lancement

### Étape 1 — Téléverser le firmware Arduino

1. Ouvrir `Arduino/SolarTracker/SolarTracker.ino` dans l'IDE Arduino.
2. Installer les bibliothèques :
   - `DHT sensor library` (Adafruit)
   - `SoftwareWire`
   - `Servo` et `EEPROM` sont fournies avec l'IDE.
3. Sélectionner la carte **Arduino UNO** et le bon port.
4. Téléverser.

Le capteur configuré par défaut est le DHT11 (`DHT dht(PIN_DHT, DHT11)`). Pour un DHT22, remplacer `DHT11` par `DHT22`.

### Étape 2 — Installer et lancer le serveur Python

```powershell
python -m pip install -r requirements.txt

# Simulation sans matériel (idéal pour une présentation)
python app.py --demo

# Détection automatique du port Arduino
python app.py

# Port explicite
python app.py --port COM3
```

Sur Linux, le port série ressemble à `/dev/ttyUSB0` ou `/dev/ttyACM0`.

### Étape 3 — Ouvrir le dashboard

Ouvrir `http://localhost:5000` dans un navigateur.

Le serveur écoute sur `0.0.0.0:5000`, ce qui permet aussi d'y accéder depuis un autre appareil du réseau local. Les graphiques utilisent Chart.js chargé depuis un CDN : une connexion Internet est nécessaire pour les afficher.

---

## 8. Utilisation du dashboard

### Cartes principales
- **Panneau solaire** : tension panneau, ensoleillement estimé (moyenne des LDR), état de charge.
- **Batterie** : pourcentage estimé, tension globale, état (en charge ou décharge/stable).
- **Pompe** : puissance, tension/courant, état, énergie consommée, boutons manuel et mode auto.
- **Environnement** : température, humidité, barre de progression.
- **Suivi solaire** : valeurs des 4 LDR, angles azimut/inclinaison, mode auto, étalonnage, curseurs manuels.
- **Alertes** : liste des anomalies détectées.
- **Graphiques** : tensions panneau/batterie et température/humidité sur 30 minutes.

### Boutons et commandes

| Commande | Effet |
|---|---|
| `AUTO:1` / `AUTO:0` | Active ou désactive le suivi automatique. |
| `PAN:<angle>` | Positionne l'azimut en manuel (10 à 170°). |
| `TILT:<angle>` | Positionne l'inclinaison en manuel (20 à 150°). |
| `PUMP:1` / `PUMP:0` | Active ou coupe la pompe en manuel. |
| `PUMPAUTO:1` / `PUMPAUTO:0` | Active ou désactive la pompe automatique par température. |
| `TMAX:<valeur>` | Modifie le seuil de température de la pompe (valeur entière). |
| `CAL` | Étalonne les 4 LDR. |
| `CALRESET` | Réinitialise les gains d'étalonnage à 1. |

### Procédure d'étalonnage des LDR
1. Placer les 4 LDR sous une lumière homogène (par exemple une feuille blanche translucide au-dessus).
2. Cliquer sur **Étalonner LDR** et confirmer.
3. Le firmware calcule un gain par capteur (borné entre 0,5 et 2,0) et le sauvegarde en EEPROM.

### Alertes automatiques
- Batterie faible : tension batterie < 2,2 V par élément, soit 4,4 V pour 2 éléments.
- Température élevée : température > 45 °C.
- Pas de soleil : moyenne des LDR < 80 → mode repos.
- Incohérence : tension panneau < 1 V alors que la moyenne des LDR > 300 → vérifier le câblage.

### API HTTP

| Méthode | Route | Description |
|---|---|---|
| GET | `/` | Dashboard web. |
| GET | `/api/data` | Dernière mesure enrichie (JSON). |
| GET | `/api/history?minutes=30` | Historique sur les N dernières minutes. |
| POST | `/api/command` | Envoie une commande `{"cmd": "..."}` à l'Arduino. |
| GET | `/api/export.csv` | Export de tout l'historique en CSV. |

Colonnes du CSV : `ts`, `pv_p_W`, `load_p_W`, `bat_V`, `temp_C`, `hum_%`, `pv_V`, `pv_mA`. Les colonnes `pv_p_W` et `pv_mA` restent vides tant que le courant du panneau n'est pas mesuré.

---

## 9. Algorithme de suivi solaire

Le suivi est exécuté toutes les 30 ms en mode automatique.

- Les 4 LDR sont lissées : `ldrF += SMOOTH_LDR * (valeur - ldrF)` avec un coefficient de 0,6.
- Erreurs normalisées (indépendantes de l'intensité lumineuse) :
  - `eP = ((hg + bg) - (hd + bd)) / S` pour l'azimut.
  - `eT = ((hg + hd) - (bg + bd)) / S` pour l'inclinaison.
  - `S = hg + hd + bg + bd + 1`.
- Zone morte : `DEADBAND = 0,03`.
- Mode rapide si `|erreur| > 0,12` : saut de `K_FAST × |erreur|`, plafonné à 40°.
- Mode fin sinon : pas de `K_DEG × (|erreur| - zone morte)`, plafonné à 3°.
- Après un saut supérieur à 4°, attente de stabilisation : 30 ms + 5 ms par degré avant de relire les LDR.
- Nuit : retour progressif vers la position de repos (`PAN_PARK = 90°`, `TILT_PARK = 90°`).
- Sens de rotation réglables via `PAN_DIR` et `TILT_DIR` (`1` ou `-1`).

Paramètres principaux dans le sketch : `DEADBAND`, `BIG_ERR`, `K_FAST`, `MAX_JUMP`, `K_DEG`, `MAX_STEP`, `SMOOTH_LDR`, `NIGHT`, `MS_PER_DEG`.

---

## 10. Limites et points d'attention

- **Courant panneau non mesuré** : seule la tension du panneau est connue. Pour afficher sa puissance réelle, ajouter un second INA219 (adresse 0x41) sur le même bus I2C.
- **État de charge estimé** : `charging = pv_v > bat + 0,5 V`.
- **Pourcentage batterie indicatif** : interpolation linéaire entre 2,0 V (0 %) et 3,0 V (100 %) par élément, à adapter à la chimie réelle des batteries.
- **Précision DHT11** : quelques degrés d'incertitude ; préférer un DHT22 pour une mesure plus fine.
- **Alimentation des servos** : ne pas les alimenter par l'Arduino ; utiliser le buck 5 V avec le condensateur de 470 µF.
- **Sécurité des diviseurs** : vérifier que la tension maximale divisée reste toujours inférieure à 5 V.
- **Mode démo** : les valeurs sont simulées (cycle solaire, température, pompe) et ne reflètent pas des mesures réelles.
- **Chart.js** : chargé depuis un CDN, donc les graphiques nécessitent Internet.

---

## 11. Pistes d'amélioration

- Ajouter un INA219 pour mesurer la puissance du panneau et calculer le rendement.
- Remplacer le suivi tout-ou-rien par une régulation PID ou un suivi plus fin.
- Passer sur ESP32 pour intégrer Wi-Fi, MQTT et une interface cloud.
- Enregistrer l'historique sur carte SD en secours.
- Adapter la courbe de batterie à la chimie utilisée (LiFePO4, plomb, etc.).
- Ajouter une authentification sur les commandes si le dashboard est exposé sur un réseau.
- Ajouter un mode nuit physique (interrupteur ou capteur de courant) pour couper les servos.

---

## 12. Support de présentation

Le fichier `PRESENTATION.md` contient un déroulé complet : plan des diapositives, contenu à afficher, notes de présentation, scénario de démonstration et questions fréquentes.
