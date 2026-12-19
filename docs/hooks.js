/* Preserve legacy #lan-de and #poly-de German chapter fragments. */
(function () {
  function syncLegacyLangHash() {
    if (location.hash === '#lan-de' || location.hash === '#poly-de') {
      const st = window.SCManual.getState();
      st.lang = 'de';
      history.replaceState(null, '', location.hash.replace(/-de$/, ''));
    }
  }
  syncLegacyLangHash();
  window.addEventListener('hashchange', syncLegacyLangHash, true);
})();
