# Phone designs

The **feedback screens** designs of the installation are now coded in this map. Until now, the phone page was a simple AI design with basic feedback. Here we made a proper design for every moment of the installation.

This map has **no Arduino code and no display**, only the phone screens, as separate HTML and CSS pages.

## What changed
1. **One page per moment**: Every situation in the installation has its own screen:

   | Screen | When | Text |
   | --- | --- | --- |
   | [idle](idle/index.html) | Waiting for a book | "Magisch boek? Hier in de klep!" with an arrow pointing to the klep |
   | [active](active/index.html) | An animal is found | "Jippie! Gevonden!" with the big counter between stars |
   | [waiting](waiting/index.html) | The animal is playing on the hologram | "Even wachten... Kijk, daar is het dier!" with a turning hourglass |
   | [error-book](error-book/index.html) | A book without an animal is scanned | "Oeps! Dit klopt niet... Zoek een magisch boek!" |
   | [win](win/index.html) | All 100 animals are free | "Hoera! Alle dieren zijn vrij!" with a medal |

2. **Small animation**: On the waiting screen, the hourglass turns 45° at a time with a short pause in between.

## How to view
Open one of the `index.html` files in Live Server. Use the phone view in the browser's developer tools to see how it looks on a phone.