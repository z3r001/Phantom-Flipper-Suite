# tools/site: porțile de calitate pentru site

Folderul ăsta nu se publică. GitHub Pages servește doar `docs/`, iar uneltele de aici sunt pentru cine modifică site-ul. Au intrat în repo pe 12 decembrie 2026, odată cu versiunea site v1.0.0.

Cele două site-uri stau pe **aceeași origine** (`https://z3r001.github.io`), așa că se verifică întotdeauna împreună:

- repo `z3r001/z3r001.github.io` → `https://z3r001.github.io/` (pagina de proiecte);
- repo `z3r001/Phantom-Flipper-Suite`, folderul `docs/` → `https://z3r001.github.io/Phantom-Flipper-Suite/`.

## Ce face fiecare unealtă

| Fișier | Ce verifică | Cere browser? |
|---|---|---|
| `verifica_site.py` | Poarta statică, peste 60 de reguli: CSP prezent și cu hash corect, Analytics doar după acord, titluri/descrieri, canonical, hreflang reciproc, sitemapuri, robots, JSON-LD și entitatea `Person` unică, linkuri și imagini existente (inclusiv `srcset`), 404 cu căi absolute, numele standardului TETRA | nu |
| `tests/test_verifica.py` | 40 de mutanți: strică câte un lucru și cer ca `verifica_site.py` să pice cu mesajul corect | nu |
| `test_browser.py` | Peste 320 de verificări în Chrome: fluxurile de consimțământ, CSP la rulare cu `gtag.js` real servit local, tastatură, fără JavaScript, 404 la orice adâncime, crawl, linkuri externe | Chrome |
| `test_engines.py` | Aceleași promisiuni în Firefox și WebKit (motorul Safari) | Playwright |
| `check_schema.py` | Tipuri și proprietăți JSON-LD față de vocabularul real schema.org | Chrome |
| `measure.py` | Tabela de scor: validatorul W3C Nu, axe-core (WCAG 2.2 AA) și Lighthouse pe mobil și desktop | Chrome, Java, Node |
| `test_ux.py` | Poarta UI/UX: un singur CTA principal deasupra pliului (360/768/1440), INP cu CPU 4x, CLS, inele de focus ≥ 3:1 | Chrome |
| `test_report.py` | Pagina pe care o deschide telefonul din tag-ul NFC al unui raport: ce arată, fișierul salvat bit cu bit, Da și Nu, fără internet, linkuri stricate, contrast | Chrome |
| `pixel_snap.py` | Capturi full-page pe o matrice fixă și comparație pixel cu pixel (dovedește că un refactor CSS nu schimbă nimic vizual) | Chrome |
| `page_weight.py` | Cereri și octeți la prima vizită, înainte și după | Chrome |
| `text_diff.py` | Diferența de text vizibil față de commitul curent | nu |
| `serve.py` | Server local care imită GitHub Pages: două repo-uri, redirect `/dir` → `/dir/`, 404-urile corecte | nu |
| `site.css` + `sync_css.py` | Foaia de stil unică, copiată identic în toate paginile | nu |
| `frame_screens.py` + `frame_blank.png` | Nu verifică, desenează: pozele înrămate din `docs/media/`, din cadrele pe care le scoate `tools/manual/manual.py --screens` | nu |
| `film_screens.py` | Tot desenează: filmul de pe prima pagină, `docs/media/ts_film_en.gif`. Pornește aplicația pe simulator și păstrează ce arată ecranul, din zecime în zecime de secundă | nu |

## Comenzile de bază

```bash
# în repo-ul Phantom-Flipper-Suite, cu z3r001.github.io clonat alături în ../z3r001.github.io
python3 tools/site/verifica_site.py --root ../z3r001.github.io --project docs
SITE_ROOT="$PWD/../z3r001.github.io" SITE_DOCS="$PWD/docs" python3 -m pytest -q tools/site/tests
```

Ambele trebuie să iasă verzi (`RESULT: 0 ERR, 0 WARN`) înainte de orice push. Workflow-ul `.github/workflows/site-check.yml` rulează exact aceste două comenzi la fiecare push care atinge `docs/`.

## Reguli care se strică ușor (citește-le înainte să editezi)

1. **Scriptul inline din `<head>`** (cel care citește `pfs-theme`) e permis de CSP prin hash-ul lui `sha256-…`. Dacă îi schimbi un singur caracter, browserul îl blochează și tema clipește la încărcare. Verificatorul îți tipărește hash-ul nou: îl pui în meta-ul CSP din **toate** paginile.
2. **Stilul** se editează doar în `tools/site/site.css`, apoi rulezi `python3 tools/site/sync_css.py ../z3r001.github.io docs`. Dacă editezi un `<style>` direct în pagină, verificatorul pică cu „stylesheets drifted”.
3. **Google Analytics** se încarcă numai din `docs/assets/site.js`, după Accept. Nu pune la loc snippetul `gtag.js` în HTML: e exact ce a reparat versiunea asta.
4. **TETRA**: standardul ETSI se scrie TETRA, fără puncte. Aplicația se numește „TETRA Sniffer”. Verificatorul pică dacă standardul apare cu puncte.
5. **Adresele vechi**: până la 2.5 aplicația s-a numit altfel. Cele două pagini din `law-enforcement-sniffer/` trimit la cele noi, iar `assets/site.js` face același lucru pe 404 pentru manuale și descărcări.
5. **Pagină nouă**: o adaugi în ambele limbi, cu `hreflang` reciproc și cu `canonical` = URL-ul public. O treci și în `docs/sitemap.xml` (cu `xhtml:link`), îi pui un singur `<h1>`, `<main id="main">`, linkul spre confidențialitate și butonul „Cookie settings” din subsol. Apoi rulezi verificatorul.
6. **404**: în `docs/404.html` toate căile sunt absolute (`/Phantom-Flipper-Suite/...`), pentru că pagina e servită la orice adâncime.
7. **Versiune nouă a aplicației**: `docs/download/tetra_sniffer.fap` și `.sha256` se schimbă împreună cu `tetra-sniffer/dist/BUILD_INFO.txt`. Pagina Releases nu se face singură: Actions → „Publish the release” → Run workflow (`.github/workflows/release.yml`), iar el se oprește dacă fișierele nu se potrivesc.
