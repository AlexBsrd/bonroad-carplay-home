# Trames du boîtier CAN (BMW X1 E84)

Ce que le boîtier CAN (protocole RZC, version « BMW- 4.00-250827 ») envoie à l'écran, déduit des
enregistrements faits sur une seule voiture (26 démarrages) et du décodeur du firmware.

**Fiabilité** : ✔ vérifié en voiture ou par recoupement chiffré ; ≈ probable, déduit des trames seules.

## Liaison

`/dev/ttyS1`, 38400 bauds. Trame : `2e CMD LEN DONNÉES CHK`, avec `CHK = 0xff - (CMD + LEN + somme des DONNÉES)`.
Octet seul `ff` de l'écran vers le boîtier : accusé de réception.

## 0x24 : état de la voiture

| Octet | Bit | Sens | |
|---|---|---|---|
| 0 | `80` `40` `20` `10` | portes (laquelle est laquelle : à déterminer) | ≈ |
| 0 | `08` | coffre | ≈ |
| 0 | `01` | toujours à 1 | |
| 1 | `80` | radars actifs : mis par la marche arrière, reste jusqu'au bouton PDC ou à la reprise de vitesse | ✔ |
| 1 | `20` | ceinture conducteur attachée : jamais plus de 2 km/h sans | ≈ |
| 1 | `08` | frein à main : jamais actif en roulant | ≈ |
| 1 | `04` | marche arrière enclenchée : environ 1 s avant `80`, jamais plus de 8 km/h | ≈ |
| 1 | `02` | feux allumés | ✔ |
| 1 | `10` `01` | toujours à 1 | |

## 0x35 : données de conduite (13 octets, plusieurs fois par seconde)

| Octets | Sens | |
|---|---|---|
| 0, bit `04` | feux de croisement (pas le moteur) | ✔ |
| 0, bit `08` | pleins phares : vu de nuit seulement, en roulant | ≈ |
| 0, bits `10` et `20` | clignotants, jamais ensemble (gauche/droite : à déterminer) | ≈ |
| 1 | vitesse en km/h (la distance intégrée colle au compteur) | ✔ |
| 2-3 | autonomie en km | ✔ |
| 4-5 | régime moteur en tr/min : environ 917 au ralenti, 0 moteur coupé | ✔ |
| 6 | température extérieure : valeur / 2 - 40 °C | ✔ |
| 7-9 | compteur en km | ✔ |
| 11 | réservoir en litres, erreur observée d'environ 3 L (voir plus bas) | ≈ |
| 10, 12 | toujours 0 | |

## Autres trames

| Trame | Sens | |
|---|---|---|
| 0x20 | touche : `code état`, état 1 = appui, 0 = relâché. Seul code vu : `18` (bouton inconnu) | ≈ |
| 0x22 | radars arrière : gauche ext., gauche int., droite ext., droite int. ; 0 rien, 1 très proche à 6 loin, plus de 6 pas de mesure | ✔ |
| 0x23 | radars avant, même format | ✔ |
| 0x29 | angle du volant, envoyé presque uniquement radars actifs | ≈ |
| 0x36 | date et heure de la voiture : `aa mm jj hh mn ss` | ✔ |
| 0x30 | version du boîtier, en texte | ✔ |
| 0x14, 0x37, 0x38, 0x3a | constantes (`64`, `0200`, `0400800000`, `0100`) | |

## Ce que le boîtier n'envoie pas

- **Température moteur** : aucun octet ne suit la chauffe.
- **Volume de l'autoradio** : aucune trame ne change avec la molette.
- **Consommation moyenne** : absente, et le décodeur BMW du firmware ne lit que les touches. Elle ne se déduit
  pas bien de la jauge (octet 11), trop imprécise : après un plein, elle est passée de 51 à 54 L en
  7 km sans ravitaillement, puis de 54 à 48 L en 83 km. Sur 90 km, la baisse de 3 L donnerait 3,3 L/100 quand le
  tableau de bord affichait environ 8. Un plein se verrait en revanche très bien (saut de plusieurs dizaines de litres).
