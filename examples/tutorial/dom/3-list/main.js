const list = document.getElementById("list");
let selected = null;

for (let i = 1; i <= 50; i++) {
    const li = document.createElement("li");

    li.textContent = `Item ${i}`;
    li.addEventListener("click", () => {
        selected?.classList.remove("selected");
        li.classList.add("selected");
        selected = li;
    });
    list.append(li);
}
