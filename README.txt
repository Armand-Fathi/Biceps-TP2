Description de l'architecture du code
La logique du projet est clairement divisée en deux parties : l'analyse de la ligne de commande (frontend) et la communication réseau (backend). Il est principalement composé des fichiers suivants :

biceps.c (Programme principal du Shell et analyse de la ligne de commande) : C'est le point d'entrée principal du programme. Il utilise la bibliothèque readline pour fournir une invite de commande interactive, et se charge de recevoir, d'analyser (avec le support de commandes multiples séparées par des points-virgules ;) et d'exécuter les entrées de l'utilisateur. Il utilise fork et execvp pour exécuter des commandes système externes, tout en intégrant plusieurs commandes internes personnalisées (telles que cd, pwd, exit). De plus, il agit comme le contrôleur frontend du service réseau, offrant des commandes spécifiques comme beuip start/stop (pour gérer le service en arrière-plan) et mess (pour envoyer des messages ou voir la liste).

creme.c & creme.h (Service réseau et protocole P2P) : Ces deux fichiers implémentent le protocole de communication BEUIP sous-jacent. La fonction run_servbeuip dans creme.c est utilisée pour exécuter un serveur UDP dans un processus enfant indépendant, écoutant sur le port 9998. Ce service gère les diffusions (broadcasts) sur le réseau local (notifications de connexion/déconnexion), maintient la liste des nœuds actuellement en ligne (Peers), et reçoit/affiche les messages réseau. De plus, ce fichier fournit un ensemble de fonctions d'interface locales (telles que creme_send_all, creme_send_msg), permettant au Shell (frontend) de communiquer avec le serveur réseau (backend) via l'adresse de bouclage local (127.0.0.1).


Makefile (Configuration de compilation) : Contient les règles de compilation du projet. Il configure le compilateur gcc et lie la bibliothèque libreadline (-lreadline) pour prendre en charge l'historique et l'édition de la ligne de commande. Une simple commande make permet de compiler et de lier le code source pour créer l'exécutable final biceps.

Démarrage rapide
Exécutez make dans le terminal pour compiler le projet.

Lancez ./biceps pour accéder au Shell personnalisé.

À l'invite de Biceps, tapez beuip start <votre_pseudo> pour démarrer le service de messagerie en arrière-plan.

Utilisez mess all <message> pour diffuser un message, ou mess liste pour voir les utilisateurs en ligne.