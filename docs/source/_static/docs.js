document.addEventListener("DOMContentLoaded", () => {
  const search = document.querySelector(".mast input");
  const results = document.getElementById("search-results");
  if (search && results) {
    search.value = new URLSearchParams(location.search).get("q") || "";
    if (!search.value.trim()) {
      const heading = document.createElement("h1");
      heading.textContent = "Search the documentation";
      const hint = document.createElement("p");
      hint.textContent = "Try a function name like assert_equal or a topic like fixtures.";
      results.append(heading, hint);
      search.focus();
    }
  }
  if (search) document.addEventListener("keydown", event => {
    if (event.key !== "/" || event.metaKey || event.ctrlKey || event.altKey ||
        event.target.isContentEditable || event.target.closest("input, textarea, select")) return;
    event.preventDefault();
    search.focus();
    search.select();
  });

  if (!navigator.clipboard) return;
  for (const pre of document.querySelectorAll("article .highlight pre")) {
    const block = pre.closest(".highlight");
    const button = document.createElement("button");
    button.className = "copy-snippet";
    button.type = "button";
    button.setAttribute("aria-label", "Copy code");
    button.title = "Copy code";
    button.innerHTML = '<svg viewBox="0 0 24 24" aria-hidden="true"><rect x="8" y="8" width="13" height="13" rx="2"/><path d="M15 5V3H3v12h2"/></svg>';
    const icon = button.firstChild;
    let timer;
    button.addEventListener("click", async () => {
      try {
        await navigator.clipboard.writeText(pre.textContent);
        button.textContent = "Copied";
      } catch {
        button.textContent = "Select text to copy";
      }
      button.setAttribute("aria-label", button.textContent);
      clearTimeout(timer);
      timer = setTimeout(() => {
        button.replaceChildren(icon);
        button.setAttribute("aria-label", button.title);
      }, 2000);
    });
    (block.closest(".editor")?.querySelector(".filename") || block).append(button);
  }
});
