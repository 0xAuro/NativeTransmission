#include "core/settings_lang.hpp"

namespace mt::detail {
namespace {

constexpr SettingsStrings kStrings = {
    .tabs = {"Transmission", "Performances", "Échappement", "Aides", "HUD et compteurs", "Disposition HUD",
             "Commandes"},
    .sections =
        {
            "Mode et démarrage",
            "Manuel et embrayage",
            "Automatique et Sport",
            "Passage et roue libre",
            "Châssis et freins",
            "Launch Control",
            "Rupteur et moteur",
            "Volume et acoustique",
            "Pops et détonations",
            "Crépitements décélération",
            "Flammes et fumée",
            "Traction et stabilité",
            "Combat et réalisme",
            "Poids lourds et utilitaires",
            "Aéronefs",
            "Compteur principal",
            "Apparence",
            "Badges d'état",
            "Instruments",
            "Télémétrie et chronos",
            "Commandes",
            "Clavier et souris",
            "Système",
            "Langue",
        },
    .rows = {{
        // ---- Tab 0: Transmission (22) ----
        {"Mode au démarrage",
         "Mode actif au début : Auto natif, Auto réel (PRND) ou Manuel. Changez avec {shift_up} + "
         "{shift_down} ou {key_toggle}."},
        {"Cycle 3 modes (Auto réel)",
         "Alterne Auto natif, Auto réel (PRND) et Manuel. En Auto réel, appuyez pour R/N/D ou maintenez "
         "{shift_down} à l'arrêt pour P."},
        {"Rapport au démarrage",
         "Rapport engagé en Manuel ou Auto réel : 1re, Neutre (N), Park (P) ou Sport (S). Revient en 1re/D si "
         "Sport est coupé."},
        {"Park auto en station",
         "Passe automatiquement en Park (P) en ouvrant un menu de station-service à l'arrêt en Auto réel ou "
         "Manuel."},
        {"Embrayage requis",
         "Refuse les changements de rapport en Manuel si la touche d'embrayage n'est pas maintenue."},
        {"Point de patinage",
         "Progressivité de prise d'embrayage au relâchement (10% à 90%). Bas = prise franche ; haut = "
         "patinage doux."},
        {"Maintien du régime",
         "Conserve l'inertie des RPM lors des passages et départs embrayés pour des relances plus vives."},
        {"Protection surrégime",
         "Bloque les rétrogradages dépassant ce multiple de zone rouge (défaut 1.15x). Coupé = autorise les "
         "surrégimes."},
        {"Rétrogradage auto en 1re",
         "En mode Manuel, un freinage brusque jusqu'à l'arrêt repasse automatiquement en 1re vitesse."},
        {"Blocage marche arrière",
         "Empêche de passer de la 1re à la marche arrière tant que le véhicule avance à plus de 3 MPH."},
        {"Mode Sport (PRNDS)",
         "Ajoute Sport (S) après Drive (D). S active les passages rapides, le maintien de rapport et les "
         "valves ouvertes (+3.5 dB)."},
        {"Passages rapides Auto", "Passages plus vifs en Auto réel (D) sans modifier la boîte Auto native."},
        {"Maintien en roue libre",
         "Conserve le rapport dans la plage de puissance en roue libre en Auto réel au lieu de monter tôt."},
        {"Manuel temp. (Auto natif)",
         "Appuyez sur {active_shift_up} / {active_shift_down} en Auto natif pour tenir un rapport (D-MAN). "
         "Revient en Auto en croisière."},
        {"Coupure gaz au passage",
         "Coupe brièvement les gaz à la montée en Manuel pour une chute de RPM nette. Coupez pour passer "
         "pied au plancher."},
        {"Durée coupure gaz",
         "Durée de coupure des gaz et de montée de rapport en Manuel (20 ms à 500 ms ; défaut 120 ms)."},
        {"Passages manuels rapides",
         "Enclenche les rapports instantanément comme une boîte séquentielle, en remplaçant la coupure gaz."},
        {"Rampement au ralenti",
         "Avance douce automatique en 1re, 2e et R sans frein ni embrayage. Désactivé en Park (P) et dès la "
         "3e."},
        {"Force du rampement",
         "Règle la poussée du véhicule lors du rampement au ralenti (0.2x à 2.0x ; défaut 1.0x)."},
        {"Frein moteur",
         "Frein moteur physique sur roues motrices selon RPM, rapport, masse et rayon de roue, sans feux stop."},
        {"Frein moteur en Drive (D)",
         "Applique le frein moteur en roue libre en Auto réel Drive (D). Coupé = réservé au Manuel et Sport "
         "(S)."},
        {"Feux stop auto à l'arrêt",
         "Garde les feux stop allumés à l'arrêt complet en Auto jusqu'à l'accélération, la marche arrière ou "
         "l'arrêt moteur."},

        // ---- Tab 1: Performance (10) ----
        {"Chauffe des pneus",
         "Patinage et glisses prolongés chauffent chaque pneu, réduisant le grip jusqu'à 15%. Cède auto la "
         "main à DriveLab."},
        {"Chauffe et fading freins",
         "Synchronise disques rouges et perte d'efficacité selon masse, vitesse et flux d'air en Manuel et "
         "Auto réel."},
        {"Retour fading gâchette",
         "Pulsation gâchette gauche en surchauffe freins (requiert Retour grip gâchettes) : 3 salves, Lent ou "
         "Cadencé."},
        {"Roues arrière directrices",
         "4WS asservi à la vitesse sur sportives compatibles : sens opposé à basse vitesse, même sens sur "
         "autoroute."},
        {"Launch Control",
         "Maintenez Frein/Frein à main (ou Embrayage) + {throttle} à l'arrêt pour préparer le régime de "
         "départ anti-creux."},
        {"Déclencheur Launch",
         "Choisissez {brake} + {throttle} ou {handbrake} + {throttle} pour le Launch Control ({handbrake} "
         "libère {brake} pour burnouts)."},
        {"RPM cible Launch",
         "Régime cible adaptatif en pourcentage de la zone rouge du véhicule (30% à 90% ; défaut 55%)."},
        {"Mise en pression turbo",
         "Fait monter le son de charge turbo pendant le maintien en Launch Control sur véhicules turbocompressés."},
        {"Style de rupteur",
         "Origine : défaut du jeu | Doux : plafond fluide | Dur : coupure sèche rebondissante avec pops et "
         "flammes."},
        {"Son régime au point mort",
         "Pilote fluidement la tonalité moteur en accélérant au Neutre, en Park ou embrayage enfoncé."},

        // ---- Tab 2: Exhaust (23) ----
        {"Gain volume échappement",
         "Augmente le volume natif moteur et échappement (0.0 à 8.0 dB). Sport (S) et Valves ajoutent +3.5 "
         "dB max 8.0 dB."},
        {"Valves ouvertes (Manuel)",
         "Ouvre les valves d'échappement (+3.5 dB comme en mode Sport) en Manuel, plafonné à 8.0 dB."},
        {"Acoustique échappement",
         "Ajoute résonance et basses de tunnels, ponts et murs aux détonations tout en gardant l'air libre "
         "net."},
        {"Effets sur véhicules stock",
         "Autorise pops, crépitements et flammes sur véhicules d'origine sans amélioration moteur Niveau 1."},
        {"Pops et détonations",
         "Déclenche les détonations natives et flammes d'atelier à haut RPM, au lever de pied et au rupteur."},
        {"Pops min. (passage)",
         "Nombre minimal de pops par passage ou lever de pied éligible (0 à 6 ; 0 autorise des passages "
         "silencieux)."},
        {"Pops max. (passage)",
         "Nombre maximal de pops par passage éligible (1 à 6). Chaque passage tire une valeur entre Min et "
         "Max."},
        {"Intervalle rafale pops",
         "Délai fixe entre deux pops d'une même rafale au changement de rapport (50 ms à 300 ms ; défaut 110 "
         "ms)."},
        {"Intervalle aléatoire",
         "Non = délai fixe. Oui = tire un délai aléatoire entre Intervalle min. et max. pour chaque pop."},
        {"Intervalle min.",
         "Délai aléatoire minimal entre deux pops consécutifs en rafale (50 ms à 300 ms ; défaut 60 ms)."},
        {"Intervalle max.",
         "Délai aléatoire maximal entre deux pops consécutifs en rafale (50 ms à 300 ms ; défaut 160 ms)."},
        {"RPM min. des pops",
         "Pourcentage minimal de la zone rouge requis pour déclencher un pop au passage (30% à 95%)."},
        {"Fréquence des pops",
         "Probabilité de détonation sur les passages éligibles et au rupteur dur (10% à 100% ; défaut 80%)."},
        {"Crépitements au lever",
         "Joue uniquement des crépitements audio à l'échappement en lâchant l'accélérateur. Aucune flamme "
         "ajoutée."},
        {"Pops max. crépitement", "Nombre maximal de crépitements sur un seul lever de pied (1 à 12 ; défaut 6)."},
        {"Intensité crépitement",
         "Règle la cadence et la densité des crépitements en décélération (10% à 100%). Plus haut = plus "
         "dense."},
        {"Durée crépitement",
         "Durée des crépitements après avoir relâché l'accélérateur (200 à 3000 ms ; défaut 1200 ms)."},
        {"RPM min. crépitement",
         "Pourcentage minimal de la zone rouge requis pour lancer les crépitements (20% à 85%)."},
        {"Vitesse min. crépitement",
         "Vitesse minimale (MPH) pour activer les crépitements en décélération (0 à 80 ; 0 = aussi à "
         "l'arrêt)."},
        {"Flammes d'échappement",
         "Ajoute des flammes standard aux véhicules sans flammes natives (coupez pour garder les couleurs "
         "custom)."},
        {"Taille des flammes",
         "Règle la taille des particules de flammes d'échappement ajoutées (25% à 200% ; défaut 100%)."},
        {"Intervalle des flammes",
         "Délai minimal entre deux éclairs de flamme consécutifs (100 ms à 1200 ms ; défaut 320 ms)."},
        {"Fumée d'échappement",
         "Émet des bouffées de fumée au point mort ou en charge, avec panaches épais sur poids lourds diesel."},

        // ---- Tab 3: Assists (17) ----
        {"Antipatinage (TCS)",
         "Surveille le patinage des roues motrices (exempté sous 20 MPH au départ). Sport tolère la glisse ; "
         "Complet verrouille."},
        {"Contrôle stabilité (ESC)",
         "Détecte le survirage et freine la roue avant extérieure pour stabiliser. Sport : souple ; Complet : "
         "strict."},
        {"Freinage antiblocage (ABS)",
         "Évite le blocage roue par roue (auto et moto) avec contrôle en courbe (ABS-CBC). Cède au frein à "
         "main."},
        {"Aide au drift prédictive",
         "Suit la dérive au-dessus de 25 MPH pour éviter le tête-à-queue. Le contre-braquage passe à 100%."},
        {"Retour grip gâchettes",
         "Transmet patinage, battement TCS, blocage ABS et fading freins aux gâchettes vibrantes de la "
         "manette."},
        {"Vibration au rupteur", "Fait vibrer les poignées de la manette au régime optimal de passage et au rupteur."},
        {"Protection dérapage",
         "Dose les gaz lors de fortes glisses incontrôlées pour aider à stabiliser tout en gardant votre "
         "rapport."},
        {"Embrayage auto si armé",
         "Rend la touche embrayage manette ({pad_clutch}) au jeu pour viser en voiture quand une arme est "
         "équipée."},
        {"Auto si arme équipée",
         "Bascule temporairement Manuel vers Auto natif quand une arme est sortie en véhicule, puis restaure "
         "Manuel."},
        {"Auto avec téléphone",
         "Bascule temporairement Manuel vers Auto natif lors de l'usage du téléphone ou en appel, puis "
         "restaure Manuel."},
        {"Calage du moteur",
         "Cale si le moteur s'étouffe à l'arrêt en 2e+ sans embrayer. Appuyez sur {throttle} + {clutch} (ou "
         "P/1re) pour relancer."},
        {"Usure du moteur",
         "Légère usure en Manuel due au surrégime prolongé et mauvais passages, plafonnée à 10% de santé "
         "min."},
        {"Multiplicateur d'usure", "Règle la vitesse d'usure moteur (0.1x doux à 5.0x sévère ; défaut 1.0x)."},
        {"Gamme et relais (camions)",
         "Appuyez sur {key_l} pour Gamme basse/haute (couple 1.55x) et {key_k} pour demi-rapports sur poids "
         "lourds."},
        {"Frein moteur poids lourd",
         "Relâchez les gaz au-dessus d'env. 11 MPH en prise sur un poids lourd pour ralentir par compression."},
        {"Maintien gaz avion",
         "Maintient la poussée de croisière en vol. Pas de +/-10% avec les touches vitesses ; 2x {throttle} "
         "ou {brake} annule."},
        {"Niveau gaz avion",
         "Pourcentage initial de poussée de croisière à l'activation du maintien gaz avion (20% à 90% ; "
         "défaut 50%)."},

        // ---- Tab 4: HUD & Gauges (25) ----
        {"Unité de vitesse", "Affiche la vitesse sur le compteur et les chronos drag en MPH ou KM/H."},
        {"Compteur au démarrage",
         "Mode par défaut au lancement : Complet, Minimal (rapport seul) ou Désactivé. Modifiable en jeu."},
        {"Style du HUD",
         "Choisissez parmi 10 styles visuels appliqués en direct au cadran principal et à toute la "
         "télémétrie."},
        {"Couleur d'accent", "Couleur d'accent pour les unités, bordures modernes et indicateurs actifs."},
        {"Couleur aiguille et RPM",
         "Couleur de l'aiguille, de l'arc RPM Moderne et de la barre. La zone rouge reste toujours rouge."},
        {"Couleur texte principal",
         "Couleur des chiffres de vitesse et graduations du cadran sur tous les styles HUD."},
        {"Police du HUD",
         "Choisissez Classique, Moderne, Numérique, Gras ou Personnalisée "
         "(scripts/NativeTransmission/gauge.ttf)."},
        {"Bandeau badges d'état",
         "Affiche les alertes ABS, ABS-CBC, TCS, ESC, Launch Control, Burnout et Fading freins sur le HUD."},
        {"Style des badges",
         "Texte affiche des libellés épurés ; Pastilles affiche des badges arrondis sombres par alerte active."},
        {"Couleur des badges",
         "Couleur des badges d'aide et d'état actifs (Selon l'accent suit votre Couleur d'accent HUD)."},
        {"Afficher le tachymètre",
         "Affiche la vitesse et l'unité près du compte-tours. Coupez si vous utilisez un autre compteur."},
        {"Taille du compteur",
         "Diamètre du compte-tours principal en 1080p (75 px à 400 px). S'adapte à la résolution d'écran."},
        {"Échelle widgets télémétrie",
         "Redimensionne séparément Turbo, Carburant, Capteurs, Force G, Drift et Drag (0.75x à 2.00x ; "
         "défaut 1.35x)."},
        {"Mode passager", "Si désactivé, masque le compteur lorsque vous êtes passager."},
        {"Manomètre turbo",
         "Affiche la pression turbo (PSI) en direct et le pic sur autos turbo. Se masque sur atmo et EV."},
        {"Jauge de carburant",
         "Affiche le niveau de carburant en barre et %. Clignote ambre/rouge sous le seuil de réserve."},
        {"Alerte carburant bas",
         "Pourcentage de carburant déclenchant l'alerte de réserve sur la jauge (5% à 40% ; défaut 15%)."},
        {"Capteurs moteur et climat",
         "Affiche puissance/couple, températures liquide et freins, santé moteur, patinage, volts et temp. "
         "ambiante."},
        {"Unité de température",
         "Choisissez Celsius (°C) ou Fahrenheit (°F) pour liquide, disques de frein et température ambiante."},
        {"Unité puissance et couple",
         "Choisissez US Impérial (HP & lb-ft) ou Métrique/UE (BHP & Nm) pour la puissance moteur en direct."},
        {"Voyant rapport et Launch",
         "Bandeau LED RPM progressif au-dessus du compteur + témoin Launch Control. Clignote rouge au "
         "rupteur."},
        {"Barres de pédales",
         "Barres verticales compactes en direct : Accélérateur (vert), Frein (rouge) et Embrayage (bleu)."},
        {"Sphère de force G", "Graphique 2D en direct des accélérations latérales et longitudinales avec pic en G."},
        {"Angle et chrono drift",
         "Affiche l'angle de dérive en degrés et la durée de l'enchaînement dès 8 degrés de glisse."},
        {"Chronos drag et accèl.",
         "Mesures auto 0-60, 0-100, 60-130, 1/4 mile et freinage 60-0. S'arme à chaque arrêt complet."},

        // ---- Tab 6: Controls (20) ----
        {"Mode d'entrée",
         "Auto combine manette et clavier. Choisissez Manette ou Clavier pour limiter à un seul périphérique."},
        {"Monter rapport (Manette)",
         "Appuyez sur {shift_up} pour monter. {shift_up} + {shift_down} change Manuel / Auto. {dpad_lr} pour "
         "réassigner."},
        {"Rétrograder (Manette)",
         "Appuyez sur {shift_down} pour descendre. Maintenez {shift_down} à l'arrêt pour P. {shift_up} + "
         "{shift_down} change de mode."},
        {"Embrayage (Manette)", "Maintenez {pad_clutch} pour débrayer en mode Manuel (ou Désactivé). Effet immédiat."},
        {"Mains libres (Manette)",
         "Maintenez {hands_off} pour laisser passer les touches au jeu et afficher le cycle du compteur."},
        {"Cycle compteur (B)",
         "Maintenez {hands_off} + appuyez sur {b} en voiture pour alterner HUD Complet, Rapport et Désactivé."},
        {"Changement mode Mains libres",
         "Maintenez {hands_off} + appuyez sur {a} ou {rs} en voiture pour changer de mode (Désactivé, {a} ou "
         "{rs})."},
        {"Monter rapport (Clavier)",
         "Appuyez sur {key_up} pour monter (clavier et Souris 3/4/5). Utilisez {dpad_lr} pour réassigner."},
        {"Rétrograder (Clavier)",
         "Appuyez sur {key_down} pour descendre. Maintenez {key_down} à l'arrêt pour Park (P). {dpad_lr} "
         "pour réassigner."},
        {"Basculer Park (Clavier)",
         "Appuyez sur {key_park} à l'arrêt en Manuel ou Auto réel pour engager/quitter Park (P), ou "
         "Désactivé."},
        {"Embrayage (Clavier)", "Maintenez {key_clutch} pour débrayer au clavier (ou Désactivé). Effet immédiat."},
        {"Manuel/Auto (Clavier)",
         "Appuyez sur {key_toggle} pour alterner les modes de boîte (active aussi le maintien gaz avion)."},
        {"Cycle compteur (Clavier)",
         "Appuyez sur {key_gauge} en voiture pour alterner le HUD : Complet, Rapport ou Désactivé."},
        {"Gaz progressif clavier",
         "Un appui maintenu sur {key_w} roule à mi-gaz ; double-appuyez sur {key_w} pour 100% plein gaz."},
        {"Plafond gaz progressif",
         "Gaz appliqué sur un appui simple de {key_w} avant double-appui sur {key_w} (20% à 85% ; défaut "
         "45%)."},
        {"Afficher dans menu Pause",
         "Affiche ou masque Native Transmission dans le menu Pause. Réactivable dans NativeTransmission.ini."},
        {"Vérifier les mises à jour",
         "Vérification unique au démarrage des nouvelles versions de NativeTransmission sur GitHub."},
        {"Alerte VISE obsolète",
         "Avertit au démarrage si votre version de VISE est inférieure à la version recommandée."},
        {"Journal de diagnostic",
         "Écrit l'état de boîte et capteurs dans vise.log 2 fois/s. Laissez Désactivé en jeu normal."},
        {"Langue", "Langue de cette page Paramètres. Auto suit la langue du jeu ; rouvrez la page pour appliquer."},
    }},
    .hud_layout =
        {
            .sections =
                {
                    "Compteur principal",
                    "Compteur de vitesse",
                    "Unité de vitesse",
                    "Voyant de rapport",
                    "Barres de pédales",
                    "Badges d'état",
                    "Pile télémétrie",
                    "Manomètre turbo",
                    "Jauge de carburant",
                    "Capteurs moteur",
                    "Télémétrie drift",
                    "Sphère force G",
                    "Chronos drag",
                    "Compteur minimal (rapport)",
                },
            .names =
                {
                    "Compteur",
                    "Vitesse",
                    "Unité",
                    "Voyant",
                    "Pédales",
                    "Badges",
                    "Télémétrie",
                    "Turbo",
                    "Carburant",
                    "Capteurs",
                    "Drift",
                    "Force G",
                    "Drag",
                    "Minimal",
                },
            .core_x_label = "Position centrale X (%)",
            .core_y_label = "Position centrale Y (%)",
            .core_size_label = "Taille compteur central (x)",
            .custom_position_label = "Position personnalisée",
            .x_suffix = " X (%)",
            .y_suffix = " Y (%)",
            .size_suffix = " - Taille (x)",
            .core_pos_help =
                "Position du cadran circulaire RPM et rapport en pourcentage de la largeur/hauteur d'écran (0% à "
                "100%).",
            .core_size_help =
                "Redimensionne séparément le cadran RPM et rapport (0.50x à 2.50x) sans changer les autres "
                "éléments HUD.",
            .widget_custom_pos_help =
                "Non ancre ce widget près du cadran ; Oui libère son placement X/Y partout sur l'écran.",
            .widget_xy_help =
                "Position écran en pourcentage (0% à 100%). Déplacer ce curseur active la Position personnalisée.",
            .widget_size_help =
                "Redimensionne séparément ce widget HUD (0.50x à 2.50x). Sauvegardé dans NativeTransmission.ini.",
        },
    .options =
        {
            .off = "Désactivé",
            .left_right = "Gauche/Droite",
            .language_auto = "Auto (suivre le jeu)",
            .start_mode = {"Auto natif", "Auto réel (PRND)", "Manuel"},
            .start_gear = {"1re vitesse", "Neutre (N)", "Park (P)", "Sport (S)"},
            .engine_brake = {"Désactivé", "Subtil", "Réaliste", "Fort"},
            .brake_fade = {"Désactivé", "Carbone-céramique", "Fonte", "Surchauffe forte"},
            .brake_fade_fb = {"Désactivé", "Alerte 3 salves", "Impulsion lente", "Impulsion cadencée"},
            .launch_mode = {"Désactivé", "Classique", "Sport", "Agressif"},
            .launch_trigger = {"Frein + Gaz", "Frein à main + Gaz"},
            .rev_limiter = {"Origine", "Doux", "Dur"},
            .exhaust_flame = {"Désactivé", "Passage rapide", "Retour de flamme"},
            .exhaust_dynamics = {"Désactivé", "Subtil", "Réaliste", "Fort"},
            .exhaust_smoke = {"Désactivé", "Point mort", "En charge"},
            .assist_level = {"Désactivé", "Sport", "Complet"},
            .drift_assist = {"Désactivé", "Léger", "Équilibré", "Fort"},
            .trigger_feedback = {"Désactivé", "Subtil", "Réaliste", "Fort"},
            .truck_mode = {"Désactivé", "Auto", "Toujours"},
            .speed_unit = {"KM/H", "MPH"},
            .hud_start = {"Complet", "Minimal", "Désactivé"},
            .hud_theme = {"Classique", "Moderne", "Minimal", "Sport", "Rétro", "Compte-tours", "Cyber", "Horizon",
                          "Rallye", "Anneau"},
            .hud_color = {"Rose", "Blanc", "Cyan", "Rouge", "Ambre", "Vert", "Bleu", "Violet"},
            .hud_font = {"Classique", "Moderne", "Numérique", "Gras", "Perso"},
            .hud_badge_style = {"Texte", "Pastilles"},
            .hud_badge_color = {"Selon l'accent", "Rose", "Blanc", "Cyan", "Ambre", "Rouge", "Vert"},
            .temp_unit = {"Celsius (C)", "Fahrenheit (F)"},
            .power_unit = {"HP & lb-ft", "BHP & Nm"},
            .input_mode = {"Auto", "Manette", "Clavier"},
        },
};

}  // namespace

const SettingsStrings& settings_lang_fr() noexcept {
    return kStrings;
}

}  // namespace mt::detail
