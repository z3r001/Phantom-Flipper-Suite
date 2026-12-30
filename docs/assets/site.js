/*!
 * site.js — Phantom Flipper Suite (z3r001.github.io/Phantom-Flipper-Suite/)
 *
 * Two jobs, zero dependencies, no build step:
 *   1. The theme button. The pre-paint half (read "pfs-theme", set data-theme before first paint)
 *      lives inline in <head> because waiting for this file would flash the wrong theme. That inline
 *      snippet is pinned in the page CSP by its sha256 — edit it and the hash must follow
 *      (tools/verifica_site.py screams if it doesn't).
 *   2. Cookie consent + Google Analytics, Consent Mode v2 "basic": gtag.js is NOT on the page until a
 *      human clicks Accept. Not "by scrolling you agree", not a pre-ticked box, not a pixel that fires
 *      first and asks later. Refuse is exactly as big as Accept. No decision = nothing loads.
 *
 * Storage: localStorage "pfs-consent" = {"v":1,"a":"granted"|"denied","t":<ms>}. One origin
 * (z3r001.github.io) => one decision for the root site and this project. Re-asked after 12 months or
 * when CONSENT_VERSION goes up (do that when the privacy page changes in substance).
 */
/* Up to 2.5 the app had another name. A manual or a download under the old one ends on the 404 page, which loads this file. */
(function () {
  var now = location.pathname.replace(/law-enforcement-sniffer/g, "tetra-sniffer").replace(/law_enforcement_sniffer/g, "tetra_sniffer");
  if (now !== location.pathname) location.replace(now);
})();

(function () {
  'use strict';

  var d = document;
  var w = window;
  var root = d.documentElement;
  var RO = (root.getAttribute('lang') || '').toLowerCase().indexOf('ro') === 0;

  var GA_ID = 'G-JPNQBTJHPJ';
  var CONSENT_KEY = 'pfs-consent';
  var CONSENT_VERSION = 1;
  var CONSENT_MAX_AGE = 365 * 24 * 60 * 60 * 1000;
  var THEME_KEY = 'pfs-theme';

  var T = RO ? {
    dark: 'întunecată', light: 'luminoasă',
    ccLabel: 'Cookie-uri',
    ccText: 'Google Analytics numără vizitele doar dacă accepți. Nu sunt reclame și nu se vinde nimic. Poți schimba alegerea oricând din „Setări cookie”, jos pe pagină.',
    accept: 'Accept', refuse: 'Refuz', privacy: 'Confidențialitate',
    stateGranted: 'Alegerea ta acum: acceptat.', stateDenied: 'Alegerea ta acum: refuzat.',
    privacyPath: 'ro/confidentialitate/'
  } : {
    dark: 'dark', light: 'light',
    ccLabel: 'Cookies',
    ccText: 'Google Analytics counts visits here only if you accept. There are no ads and nothing is sold. You can change your mind any time from “Cookie settings” at the bottom of the page.',
    accept: 'Accept', refuse: 'Refuse', privacy: 'Privacy',
    stateGranted: 'Your current choice: accepted.', stateDenied: 'Your current choice: refused.',
    privacyPath: 'privacy/'
  };

  // Where the site lives, from this script's own URL: works under /Phantom-Flipper-Suite/ on
  // github.io, at the root of a custom domain, and on the local test server, with no config.
  var me = d.currentScript || d.querySelector('script[src*="assets/site.js"]');
  var BASE = me && me.src ? me.src.replace(/assets\/site\.js(?:\?.*)?$/, '') : '/Phantom-Flipper-Suite/';

  /* ------------------------------------------------------------------ theme */

  function storedTheme() {
    try { return w.localStorage.getItem(THEME_KEY); } catch (e) { return null; }
  }

  function effectiveTheme() {
    var t = root.getAttribute('data-theme');
    if (t === 'dark' || t === 'light') return t;
    return w.matchMedia && w.matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light';
  }

  function paintThemeButtons() {
    var label = effectiveTheme() === 'dark' ? T.dark : T.light;
    var states = d.querySelectorAll('.theme-toggle .theme-state');
    for (var i = 0; i < states.length; i++) states[i].textContent = ': ' + label;
  }

  function initTheme() {
    var buttons = d.querySelectorAll('.theme-toggle');
    for (var i = 0; i < buttons.length; i++) {
      buttons[i].addEventListener('click', function () {
        var next = effectiveTheme() === 'dark' ? 'light' : 'dark';
        root.setAttribute('data-theme', next);
        try { w.localStorage.setItem(THEME_KEY, next); } catch (e) { /* private mode: the choice lasts this page */ }
        paintThemeButtons();
      });
    }
    // Follow the OS while the visitor hasn't picked a side.
    if (w.matchMedia) {
      var mq = w.matchMedia('(prefers-color-scheme: dark)');
      var onChange = function () { if (!storedTheme()) paintThemeButtons(); };
      if (mq.addEventListener) mq.addEventListener('change', onChange);
      else if (mq.addListener) mq.addListener(onChange);
    }
    paintThemeButtons();
  }

  /* ---------------------------------------------------------------- consent */

  // gtag must push the real `arguments` object; an array copy silently breaks gtag.js.
  w.dataLayer = w.dataLayer || [];
  function gtag() { w.dataLayer.push(arguments); }

  // Defaults first, before anything else touches the dataLayer. Everything starts denied.
  gtag('consent', 'default', {
    ad_storage: 'denied',
    ad_user_data: 'denied',
    ad_personalization: 'denied',
    analytics_storage: 'denied',
    wait_for_update: 500
  });

  var memoryChoice = null; // fallback when storage throws (Safari private mode, blocked storage)
  var gaLoaded = false;

  function readChoice() {
    var raw = null;
    try { raw = w.localStorage.getItem(CONSENT_KEY); } catch (e) { return memoryChoice; }
    if (!raw) return null;
    try {
      var o = JSON.parse(raw);
      var now = Date.now();
      if (!o || o.v !== CONSENT_VERSION) return null;
      if (o.a !== 'granted' && o.a !== 'denied') return null;
      if (typeof o.t !== 'number' || o.t > now + 86400000 || now - o.t > CONSENT_MAX_AGE) return null;
      return o.a;
    } catch (e) {
      return null; // garbage in storage = no decision, ask again
    }
  }

  function writeChoice(a) {
    memoryChoice = a;
    try {
      w.localStorage.setItem(CONSENT_KEY, JSON.stringify({ v: CONSENT_VERSION, a: a, t: Date.now() }));
    } catch (e) { /* storage blocked: the in-memory copy covers this page view */ }
  }

  function loadAnalytics() {
    // Lift the opt-out switch first: Refuse-then-Accept on the same page must resume measuring,
    // and gtag.js already in memory only needs the switch and the consent update, not a second copy.
    w['ga-disable-' + GA_ID] = false;
    gtag('consent', 'update', { analytics_storage: 'granted' });
    if (gaLoaded) return;
    gaLoaded = true;
    gtag('js', new Date());
    // Analytics only: Google signals and ad personalization stay off even after consent.
    gtag('config', GA_ID, { allow_google_signals: false, allow_ad_personalization_signals: false });
    var s = d.createElement('script');
    s.async = true;
    s.src = 'https://www.googletagmanager.com/gtag/js?id=' + encodeURIComponent(GA_ID);
    d.head.appendChild(s);
  }

  function dropAnalyticsCookies() {
    // github.io is a public suffix, so GA can only write on this host; clear both cookie scopes.
    var host = w.location.hostname;
    var jar = d.cookie ? d.cookie.split(';') : [];
    for (var i = 0; i < jar.length; i++) {
      var name = jar[i].split('=')[0].replace(/^\s+|\s+$/g, '');
      if (name === '_ga' || name.indexOf('_ga_') === 0) {
        d.cookie = name + '=; Max-Age=0; path=/';
        d.cookie = name + '=; Max-Age=0; path=/; domain=' + host;
        d.cookie = name + '=; Max-Age=0; path=/; domain=.' + host;
      }
    }
  }

  function revokeAnalytics() {
    // The documented opt-out switch: gtag.js already in memory stops sending, this page included.
    w['ga-disable-' + GA_ID] = true;
    gtag('consent', 'update', { analytics_storage: 'denied' });
    dropAnalyticsCookies();
  }

  var banner = null;
  var opener = null;

  function el(tag, attrs, text) {
    var n = d.createElement(tag);
    for (var k in attrs) if (Object.prototype.hasOwnProperty.call(attrs, k)) n.setAttribute(k, attrs[k]);
    if (text) n.textContent = text;
    return n;
  }

  function setBannerSpace(on) {
    if (!d.body) return;
    if (on && banner) {
      root.style.setProperty('--cc-h', banner.offsetHeight + 'px');
      d.body.classList.add('cc-on');
    } else {
      d.body.classList.remove('cc-on');
      root.style.removeProperty('--cc-h');
    }
  }

  function closeBanner(moveFocus) {
    if (!banner) return;
    var hadFocus = banner.contains(d.activeElement);
    banner.parentNode.removeChild(banner);
    banner = null;
    setBannerSpace(false);
    d.removeEventListener('keydown', onKey);
    w.removeEventListener('resize', onResize);
    if (moveFocus && hadFocus) {
      var target = opener || d.getElementById('main');
      if (target) {
        if (!opener && !target.hasAttribute('tabindex')) target.setAttribute('tabindex', '-1');
        try { target.focus({ preventScroll: true }); } catch (e) { target.focus(); }
      }
    }
    opener = null;
  }

  function decide(a) {
    var before = readChoice();
    writeChoice(a);
    if (a === 'granted') loadAnalytics();
    else if (before === 'granted' || gaLoaded) revokeAnalytics();
    else dropAnalyticsCookies();
    closeBanner(true);
  }

  function onKey(e) {
    // Esc only closes a banner that was reopened over an existing choice; it never decides for you.
    if ((e.key === 'Escape' || e.key === 'Esc') && banner && readChoice()) closeBanner(true);
  }

  function onResize() { setBannerSpace(true); }

  function openBanner(fromButton) {
    if (banner) { banner.querySelector('button').focus(); return; }
    opener = fromButton || null;
    var current = readChoice();

    banner = el('section', { id: 'pfs-consent', 'class': 'cc', 'aria-labelledby': 'cc-title', 'aria-describedby': 'cc-text' });
    banner.appendChild(el('p', { id: 'cc-title', 'class': 'cc-t' }, T.ccLabel));
    var text = el('p', { id: 'cc-text' }, T.ccText);
    banner.appendChild(text);
    if (current) {
      banner.appendChild(el('p', { 'class': 'cc-state', role: 'status' }, current === 'granted' ? T.stateGranted : T.stateDenied));
    }
    var row = el('div', { 'class': 'cc-b' });
    var yes = el('button', { type: 'button', 'data-cc': 'granted' }, T.accept);
    var no = el('button', { type: 'button', 'data-cc': 'denied' }, T.refuse);
    yes.addEventListener('click', function () { decide('granted'); });
    no.addEventListener('click', function () { decide('denied'); });
    row.appendChild(yes);
    row.appendChild(no);
    row.appendChild(el('a', { href: BASE + T.privacyPath }, T.privacy));
    banner.appendChild(row);

    // First in the DOM so keyboard and screen-reader users meet it before the page, while CSS pins it
    // to the bottom of the viewport for everyone else.
    var skip = d.querySelector('.skip-link');
    if (skip && skip.parentNode === d.body) d.body.insertBefore(banner, skip.nextSibling);
    else d.body.insertBefore(banner, d.body.firstChild);

    setBannerSpace(true);
    d.addEventListener('keydown', onKey);
    w.addEventListener('resize', onResize);
    if (fromButton) yes.focus();
  }

  function initConsent() {
    var openers = d.querySelectorAll('[data-cc-open]');
    for (var i = 0; i < openers.length; i++) {
      openers[i].hidden = false; // no JS = no analytics = nothing to configure, so the button stays hidden
      openers[i].addEventListener('click', function () { openBanner(this); });
    }
    var choice = readChoice();
    if (choice === 'granted') loadAnalytics();
    else if (choice === null) openBanner(null);
  }

  function boot() {
    initTheme();
    initConsent();
  }

  if (d.readyState === 'loading') d.addEventListener('DOMContentLoaded', boot);
  else boot();
})();
