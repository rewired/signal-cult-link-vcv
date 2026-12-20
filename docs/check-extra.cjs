module.exports = async function linkExtraChecks({ page, targetUrl, assert }) {
  // Check legacy #lan-de deep-link switches to German
  await page.goto(targetUrl + '#lan-de');
  await page.waitForFunction(() => window.SCManual.getState().active?.id === 'lan' && window.SCManual.getState().lang === 'de');
  assert.match(await page.locator('article').innerText(), /Verbindung herstellen/);

  await page.click('article details:has(a[href="#poly-de"]) > summary');
  await page.click('article a[href="#poly-de"]');
  await page.waitForFunction(() => window.SCManual.getState().active?.id === 'poly' && window.SCManual.getState().lang === 'de');

  // Switch back to EN on #poly
  await page.locator('[data-action="lang"][data-lang="en"]').click();
  assert.match(await page.locator('article').innerText(), /Build a modulation cable/);
};
