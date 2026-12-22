# ADR 0045: Tryby Równolegle i Pozorne przecięcie

- Status: przyjęty
- Data: 2026-12-22

## Decyzja

1. Oba tryby pracują na liniach i łukach, na których kursor spoczął na pół sekundy
   (`HeldCurve`), tak jak śledzenie pracuje na punktach. Pamiętamy cztery ostatnie;
   nowe polecenie zaczyna od zera. Zatrzymany obiekt ma znaczek dwóch kresek.
2. Równolegle dodaje do śledzenia promienie z poprzedniego punktu wzdłuż zatrzymanych
   linii, więc krzyżują się z pozostałymi promieniami.
3. Pozorne przecięcie szuka miejsca, w którym dwa zatrzymane obiekty przecięłyby się
   po przedłużeniu: linie bez końca, łuki jako całe okręgi.
4. W narożniku (koniec, przecięcie) nic się nie zatrzymuje: nie wiadomo, o którą linię chodzi.
5. Oba są domyślnie wyłączone, jak w AutoCAD-zie.

## Ograniczenia

- Elipsy i splajny nie biorą udziału: nie mają jednego kierunku ani prostego przedłużenia.
