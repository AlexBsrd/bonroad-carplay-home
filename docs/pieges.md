# Pièges rencontrés

L'écran utilise un Qt 5.3.2 **modifié par le fabricant** et un framework (`spappframework`) sans SDK : les en-têtes de
`sdk/include` sont reconstitués. Un écart d'ABI ne donne pas d'erreur, mais une corruption silencieuse.

## Plugin et framework

| Symptôme | Cause | Solution |
|---|---|---|
| Plantage au chargement | `getDependModules()` renvoie un `QSharedPointer<QStringList>`, pas un `QStringList`. Le nom du symbole est le même, rien ne le signale. | type corrigé dans `activity.h` |
| Accueil chargé, jamais affiché | type d'activité 0 | `ACTIVITY_TYPE_DEFAULT` (1) |
| Plantage aléatoire au démarrage | le constructeur du plugin est appelé hors du fil graphique | tout créer dans `onCreat()` |
| Corruption du tas | `QPixmap` fait 24 octets sur l'écran, 16 dans Qt standard | `sdk/patches/`, et un `static_assert` |
| Boucles arrêtées trop tôt | `foreach` de Qt 5.3 avec GCC 9 : un `continue` termine la boucle | `for (:)`, et `foreach` refusé à la compilation |
| Aucune donnée voiture ni radar | seul l'accueil d'origine ouvre le port du boîtier CAN | l'ouvrir nous-mêmes (`canbox.cpp`) |

## Retour de CarPlay : écran noir

Deux causes successives :

1. Le framework garde l'accueil en mémoire : `onDestory` (orthographe du fabricant) doit **cacher** la vue, pas la détruire.
2. En quittant CarPlay, il relance l'activité nommée `home`. La nôtre s'appelait autrement.

## Affichage

- Sur DirectFB, seules les `QPixmap` sont accélérées. Une `QImage` prenait de 0,2 à 3 s par image.
- Un `fsync` en flash dans un `paintEvent` fige tout.
- Les fonds floutés sont précalculés sur PC avec le même code (`tools/bake.sh`).

## Clé USB et NVM

- L'écran attend la fin de `gemn_auto.sh` : le script doit se détacher, sinon l'USB reste bloqué.
- Ne pas envoyer la sortie de l'interface sur la clé : si la clé décroche, l'interface se fige.
- `/application` est un lien : `/proc/mounts` montre `/tmp/sp/application`.
- Une clé présente au démarrage n'est pas toujours vue.
- Dans la NVM, un fichier gardé ouvert cesse d'être écrit au bout de quelques secondes : rouvrir à chaque ajout.
- Le contact peut être coupé en pleine écriture : écrire à côté, vérifier, puis renommer.

## Fausses pistes sur les données

- Le bit `04` de la trame `0x35` suit les phares, pas le moteur. L'arrêt du moteur se voit au régime.
- La jauge est trop imprécise pour en déduire une consommation.
- L'horloge est à 1970 au démarrage : mesurer les durées avec `QElapsedTimer`.
