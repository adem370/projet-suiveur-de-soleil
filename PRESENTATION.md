# Support de présentation — Solar Tracker

Document d'aide pour préparer et animer une présentation du projet **Solar Tracker**.

- **Format conseillé** : 10 à 12 diapositives, 8 à 10 minutes, plus 2 à 3 minutes de démonstration.
- **Public visé** : jury académique, équipe technique ou public curieux de domotique/énergie.
- **Idée directrice** : un système simple, sans cloud, qui associe électronique embarquée, algorithmique de régulation et supervision web.

---

## 1. Avant la présentation — checklist

### Matériel
- [ ] Arduino UNO programmé avec `Arduino/SolarTracker/SolarTracker.ino`.
- [ ] Panneau, batteries chargées, servos, relais, pompe et capteurs câblés.
- [ ] Vérifier la masse commune et la diode de roue libre.
- [ ] Prévoir une alimentation stabilisée pour la démonstration.
- [ ] Prévoir une lampe ou lampe torche pour simuler le soleil devant les LDR.

### Logiciel
- [ ] `python -m pip install -r requirements.txt` exécuté.
- [ ] `python app.py --demo` testé en amont : `http://localhost:5000` s'affiche.
- [ ] Mode matériel testé : `python app.py --port COM3` (adapter le port).
- [ ] Navigateur ouvert sur le dashboard, zoom ajusté pour la projection.
- [ ] Connexion Internet disponible pour le chargement de Chart.js.
- [ ] Port série identifié et libéré (fermer l'IDE Arduino et les autres moniteurs série).

### Plan B
- Si l'Arduino ou le port série ne répond pas : basculer sur `python app.py --demo`.
- Si Internet est absent : le dashboard fonctionne, mais les graphiques Chart.js ne se chargent pas ; prévoir une capture d'écran de secours.
- Avoir une courte vidéo ou des captures d'écran du dashboard en fonctionnement.

---

## 2. Plan des diapositives

### Diapositive 1 — Page de titre
**À afficher**
- Titre : Solar Tracker — Suiveur solaire 2 axes avec supervision web.
- Sous-titre : Arduino UNO, Flask, SQLite, dashboard temps réel.
- Nom(s) et prénom(s) des présentateurs, date, établissement ou contexte.

**Support visuel** : photo du montage ou capture d'écran du dashboard.
**Notes orales** : « Nous avons conçu et réalisé un suiveur solaire capable de s'orienter automatiquement vers la lumière, de surveiller une batterie et de piloter une pompe, le tout supervisé depuis une interface web. »

---

### Diapositive 2 — Problème et objectifs
**À afficher**
- Un panneau fixe capte moins bien le rayonnement qu'un panneau orienté.
- Objectifs :
  - Suivre la source lumineuse sur 2 axes (azimut et inclinaison).
  - Mesurer les tensions panneau et batterie, ainsi que la consommation d'une pompe.
  - Piloter automatiquement la pompe selon la température.
  - Offrir une supervision et un historique consultables dans un navigateur.
- Contraintes : système autonome, simple, sécurisé et démontrable sans matériel.

**Notes orales** : insister sur l'idée de démonstrateur complet relié à une application concrète (arrosage ou pompage).

---

### Diapositive 3 — Architecture générale
**À afficher**
- Schéma en blocs :

```text
Capteurs (4 LDR, diviseurs, INA219, DHT11)
        |
        v
   Arduino UNO  ----> Servos, relais, pompe
        |
        v (USB série 115200 bauds)
   app.py (Flask) ----> SQLite (solar.db)
        |
        v (HTTP)
   Navigateur : dashboard temps réel
```

- Trois couches : embarqué, serveur, interface.

**Notes orales** : le firmware gère le temps réel et la sécurité ; le serveur gère l'historique et l'interface ; le navigateur ne fait aucun calcul critique.

---

### Diapositive 4 — Matériel et câblage
**À afficher**
- Tableau des broches :

| Fonction | Broche Arduino |
|---|---|
| 4 LDR | A0 à A3 |
| Tension panneau | A4 |
| Tension batterie | A5 |
| INA219 (SDA / SCL) | D7 / D8 |
| DHT11 | D2 |
| Relais pompe | D6 |
| Servo azimut / inclinaison | D9 / D10 |

- Diviseurs résistifs : panneau 47 kΩ / 10 kΩ (rapport 5,7), batterie 4,7 kΩ / 10 kΩ (rapport 1,47).
- Condensateurs 100 nF sur les points milieux, 470 µF sur l'alimentation des servos.

**Support visuel** : schéma de câblage simplifié ou photo annotée.
**Notes orales** : expliquer la règle de sécurité : la tension divisée doit toujours rester sous 5 V à l'entrée de l'Arduino.

---

### Diapositive 5 — Algorithme de suivi solaire
**À afficher**
- 4 LDR lus et lissés en continu.
- Calcul d'un déséquilibre normalisé :
  - azimut : gauche moins droite ;
  - inclinaison : haut moins bas.
- Commande à deux vitesses :
  - grand écart : saut rapide proportionnel, plafonné à 40° ;
  - petit écart : réglage fin, plafonné à 3°.
- Zone morte à 3 % pour éviter les oscillations.
- Détection jour/nuit avec hystérésis et retour à la position de repos.
- Étalonnage des LDR stocké en EEPROM.

**Support visuel** : schéma des 4 LDR sur le panneau et courbe ou illustration de la zone morte.
**Notes orales** : la normalisation par la somme des luminosités rend la correction indépendante de l'intensité du soleil.

---

### Diapositive 6 — Mesures, énergie et sécurité
**À afficher**
- Mesure fiable de l'alimentation réelle de l'Arduino avec `readVcc()` : compense les chutes de tension dues aux servos ou à la pompe.
- Lecture de la tension panneau et batterie par diviseurs résistifs.
- INA219 sur la pompe : tension et courant, donc puissance consommée.
- Chaîne pompe : batterie → INA219 → relais → pompe, diode de roue libre 1N4007.
- Relais configurable (`RELAY_ACTIVE_LOW`), pompe coupée au démarrage.

**Schéma à afficher** :

```text
Batterie+ --> INA219 --> relais --> Pompe+
Pompe- --> Batterie-        (diode 1N4007 en parallèle de la pompe)
```

**Notes orales** : la sécurité matérielle et la mesure fiable sont au moins aussi importantes que l'algorithme de suivi.

---

### Diapositive 7 — Firmware et protocole série
**À afficher**
- Boucle principale :
  - commandes série traitées en continu ;
  - suivi automatique toutes les 30 ms ;
  - télémétrie toutes les secondes.
- Trame JSON envoyée à 115200 bauds :

```json
{"pv_v":17.20,"ld_v":5.00,"ld_i":180,"bat":5.80,"t":28.5,"h":55.0,
 "ldr":[700,710,690,705],"pan":120,"tilt":60,"auto":1,"pump":1,"pauto":1}
```

- Commandes acceptées : `AUTO`, `PAN`, `TILT`, `PUMP`, `PUMPAUTO`, `TMAX`, `CAL`, `CALRESET`.
- Pompe automatique : seuil de température avec hystérésis de 2 °C.

**Notes orales** : le format JSON facilite l'intégration côté Python et le débogage au moniteur série.

---

### Diapositive 8 — Serveur Flask, calculs et API
**À afficher**
- `reader` lit le port série et valide les trames.
- `process` calcule :
  - puissance pompe : tension × courant ;
  - état de charge : tension panneau > tension batterie + 0,5 V ;
  - pourcentage batterie : interpolation entre 2,0 V et 3,0 V par élément ;
  - énergie consommée cumulée en Wh ;
  - alertes.
- `logger` écrit une mesure toutes les 5 secondes dans SQLite.
- API : `/api/data`, `/api/history`, `/api/command`, `/api/export.csv`.
- Mode `--demo` pour les tests sans matériel.

**Notes orales** : le serveur est volontairement léger, sans framework lourd ni base externe ; SQLite suffit pour un historique local.

---

### Diapositive 9 — Dashboard web
**À afficher**
- Cartes : panneau, batterie, pompe, environnement, suivi solaire, alertes.
- Graphiques sur 30 minutes : tensions panneau/batterie, température/humidité.
- Commandes : mode auto, pompe manuelle/auto, seuil de température, curseurs d'angles, étalonnage.
- Mise à jour chaque seconde, export CSV.

**Support visuel** : capture d'écran du dashboard en mode démo ou en fonctionnement réel.
**Notes orales** : montrer les alertes comme moyen simple de diagnostiquer un mauvais câblage ou une batterie faible.

---

### Diapositive 10 — Démonstration
**À afficher**
- Scénario de démonstration en 4 étapes :
  1. Lancer `python app.py --demo` (ou mode matériel).
  2. Montrer les valeurs qui évoluent et les graphiques.
  3. Tester une commande (pompe ou angle) et montrer la réaction.
  4. En mode matériel : masquer partiellement un LDR avec la main ou une lampe et observer l'orientation du panneau.
- Montrer l'export CSV.
- Montrer le passage en mode manuel puis retour en mode auto.

**Notes orales** : garder la démonstration courte et préparée ; si le matériel réagit lentement, expliquer les temps de stabilisation des servos.

---

### Diapositive 11 — Limites et améliorations
**À afficher**

| Limite actuelle | Amélioration envisagée |
|---|---|
| Courant panneau non mesuré | Ajouter un second INA219 (adresse 0x41) |
| État de charge et pourcentage estimés | Adapter la courbe à la chimie de la batterie |
| DHT11 peu précis | Passer à un DHT22 |
| Pas de connexion réseau embarquée | Migrer vers ESP32 (Wi-Fi, MQTT) |
| Sécurité des commandes | Ajouter une authentification si exposition réseau |
| Suivi proportionnel simple | Tester un correcteur PID |

**Notes orales** : montrer que les limites sont connues et que des pistes concrètes existent.

---

### Diapositive 12 — Conclusion et questions
**À afficher**
- Un démonstrateur complet : capteurs, régulation, énergie, interface web.
- Points forts : mesure fiable, sécurité matérielle, mode démonstration, architecture simple.
- Perspective : mesure de puissance panneau, connectivité et stockage local.
- « Merci de votre attention — Questions ? »

**Notes orales** : terminer sur les trois idées à retenir : autonomie, supervision, simplicité.

---

## 3. Scénario de démonstration détaillé

### Variante sans matériel (recommandée en secours)
1. Ouvrir un terminal dans le dossier du projet.
2. Lancer `python app.py --demo`.
3. Ouvrir `http://localhost:5000`.
4. Montrer :
   - l'évolution de la température et de l'humidité ;
   - l'état de la pompe qui s'active selon la température simulée ;
   - les graphiques ;
   - le bouton AUTO et les curseurs ;
   - l'export CSV.
5. Arrêter le serveur avec `Ctrl+C`.

### Variante avec matériel
1. Vérifier que l'IDE Arduino n'occupe pas le port série.
2. Lancer `python app.py --port COM3` (remplacer COM3).
3. Vérifier que l'indicateur affiche « Arduino connecté ».
4. Masquer un LDR avec la main : le panneau doit s'orienter pour rétablir l'équilibre.
5. Tester la pompe en manuel, puis revenir en mode automatique.
6. Montrer les alertes en cas de déséquilibre volontaire (par exemple débrancher le panneau).

---

## 4. Questions fréquentes à anticiper

**Pourquoi 4 LDR et pas un capteur de position du soleil ?**
Les LDR sont simples, robustes et peu coûteux. Le suivi comparatif ne nécessite ni éphéméride ni GPS et fonctionne sous lumière diffuse.

**Comment évitez-vous les oscillations des servos ?**
Grâce à la zone morte, au lissage des mesures, au plafonnement des pas et au délai de stabilisation après un saut important.

**Comment la tension batterie est-elle mesurée sans abîmer l'Arduino ?**
Par un diviseur résistif de rapport 1,47 et un filtrage 100 nF, de sorte que 6 V au maximum donnent environ 4,08 V sur l'entrée analogique.

**Pourquoi une mesure de la tension d'alimentation réelle de l'Arduino ?**
La référence ADC de l'Arduino dépend du 5 V. `readVcc()` mesure ce 5 V réel via la référence interne 1,1 V, ce qui évite des erreurs lorsque les servos ou la pompe font varier l'alimentation.

**Pourquoi la puissance du panneau n'est-elle pas affichée ?**
Le courant du panneau n'est pas mesuré avec le matériel actuel. La tension et l'ensoleillement sont affichés ; un second INA219 permettrait de calculer la puissance réelle.

**Le pourcentage de batterie est-il fiable ?**
C'est une estimation indicative par interpolation linéaire de la tension. Il faudrait une courbe adaptée à la chimie et une mesure de courant pour plus de précision.

**Pourquoi SQLite et pas une base plus lourde ?**
Le volume de données est faible, le déploiement est local et SQLite ne demande aucune installation de serveur supplémentaire.

**Que se passe-t-il si l'Arduino se déconnecte ?**
Le serveur détecte l'erreur série, marque l'état comme déconnecté et retente la connexion automatiquement. Le dashboard affiche « Déconnecté ».

**Quelle est la consommation de l'ensemble ?**
Le courant de la pompe est mesuré par l'INA219. Le courant du panneau et des servos n'est pas mesuré séparément avec le matériel actuel.

---

## 5. Minutage indicatif (10 minutes)

| Durée | Contenu |
|---|---|
| 0:00 – 0:45 | Titre et objectif du projet |
| 0:45 – 1:45 | Problème et objectifs |
| 1:45 – 3:00 | Architecture et matériel |
| 3:00 – 4:30 | Algorithme de suivi |
| 4:30 – 5:45 | Mesures, énergie et sécurité |
| 5:45 – 7:00 | Firmware, serveur et dashboard |
| 7:00 – 8:30 | Démonstration |
| 8:30 – 9:15 | Limites et améliorations |
| 9:15 – 10:00 | Conclusion et questions |

Adapter le minutage si la démonstration se fait entièrement en direct.
