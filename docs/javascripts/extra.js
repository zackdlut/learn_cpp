/* 「蓝图与墨」主题的少量渐进增强：阅读进度条 + 章节面包屑。
   Material 的即时导航会替换 .md-content，所以逻辑都挂在 document$ 上重跑。 */

(function () {
  "use strict";

  const reduceMotion = window.matchMedia("(prefers-reduced-motion: reduce)");

  function mountProgressBar() {
    if (reduceMotion.matches || document.querySelector(".bp-progress")) return;

    const bar = document.createElement("div");
    bar.className = "bp-progress";
    document.body.appendChild(bar);

    let queued = false;
    const paint = () => {
      queued = false;
      const scrollable =
        document.documentElement.scrollHeight - window.innerHeight;
      const ratio = scrollable > 0 ? window.scrollY / scrollable : 0;
      bar.style.transform = `scaleX(${Math.min(Math.max(ratio, 0), 1)})`;
    };

    const schedule = () => {
      if (queued) return;
      queued = true;
      requestAnimationFrame(paint);
    };

    window.addEventListener("scroll", schedule, { passive: true });
    window.addEventListener("resize", schedule, { passive: true });
    paint();
  }

  /* 顶部标签只给出「C++20」这类分类名，把它补在标题上方，
     长文档里滚到一半也知道自己在哪个系列。 */
  function mountBreadcrumb() {
    const heading = document.querySelector(".md-content__inner > h1");
    if (!heading || heading.closest(".bp-hero")) return;
    if (heading.previousElementSibling?.classList.contains("bp-crumb")) return;

    const tab = document.querySelector(
      ".md-tabs__item--active .md-tabs__link"
    );
    const section = tab?.textContent.trim();
    if (!section || section === heading.textContent.trim()) return;

    const crumb = document.createElement("span");
    crumb.className = "bp-crumb";
    crumb.textContent = section;
    heading.parentNode.insertBefore(crumb, heading);
  }

  /* 即时导航会把站内链接改写成绝对地址，[href^="http"] 认不出外链，只能比对 host */
  function markExternalLinks() {
    const links = document.querySelectorAll(
      ".md-typeset a[href]:not(.headerlink):not(.md-button)"
    );
    links.forEach((link) => {
      if (link.host && link.host !== window.location.host) {
        link.classList.add("bp-external");
        if (!link.hasAttribute("rel")) link.rel = "noopener";
      }
    });
  }

  /* 源码浏览页是独立静态资源，不能被即时导航当作 SPA 页面抓取。 */
  function markCppSourceLinks() {
    document.querySelectorAll(
      '.md-typeset a[href$=".cpp"], .md-typeset a[download]'
    ).forEach((link) => {
      link.setAttribute("target", "_blank");
      link.setAttribute("rel", "noopener");
    });
  }

  function enhance() {
    mountProgressBar();
    mountBreadcrumb();
    markExternalLinks();
    markCppSourceLinks();
  }

  if (window.document$ && typeof window.document$.subscribe === "function") {
    window.document$.subscribe(enhance);
  } else if (document.readyState !== "loading") {
    enhance();
  } else {
    document.addEventListener("DOMContentLoaded", enhance);
  }
})();
