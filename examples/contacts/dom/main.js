import { contacts } from "./contacts.js";

/* A module script runs once the <layout> is in the document: its elements are there */
const $ = (id) => document.getElementById(id);
const list = $("list"), search = $("search"), filter = $("favorites-only");

let selected = contacts[0], showFavorites = false;

/* ---- The list: an <li> per contact, made once ---- */

const items = new Map();                        // contact -> <li>

for (const contact of contacts) {
    const li = document.createElement("li");

    li.innerHTML = `<div class="avatar"></div>
                    <div class="names"><div class="name"></div><div class="muted"></div></div>`;
    li.querySelector(".avatar").textContent = contact.initials;
    li.querySelector(".avatar").style.background = contact.color;
    li.querySelector(".name").textContent = contact.name;
    li.querySelector(".muted").textContent = contact.role;
    li.addEventListener("click", () => select(contact));
    items.set(contact, li);
    list.append(li);
}

/* Which rows show: the filter and the search */
function fillList() {
    const query = search.value.trim().toLowerCase();
    let shown = 0;

    for (const [contact, li] of items) {
        const visible = (!showFavorites || contact.favorite) && contact.name.toLowerCase().includes(query);

        li.hidden = !visible;                   // [hidden] is display: none
        shown += visible;
    }
    $("count").textContent = `${shown} people`;
    filter.classList.toggle("on", showFavorites);
    list.scrollTop = 0;
}

/* ---- The detail ---- */

const chart = $("chart");

for (const letter of "MTWTFSS") {
    chart.insertAdjacentHTML("beforeend", `<div class="day"><div class="fill"></div>${letter}</div>`);
}

function select(contact) {
    items.get(selected).classList.remove("selected");
    selected = contact;
    items.get(contact).classList.add("selected");

    $("face").textContent = contact.initials;
    $("face").style.background = contact.color;
    $("name").textContent = contact.name;
    $("role").textContent = contact.role;
    $("bio").textContent = contact.bio;
    $("favorite").textContent = contact.favorite ? "Remove from favorites" : "Add to favorites";
    $("favorite").classList.toggle("on", contact.favorite);

    chart.querySelectorAll(".fill").forEach((fill, day) => {
        fill.style.height = `${contact.activity[day] * 10}%`;
        fill.style.background = contact.color;
    });
}

/* ---- Events ---- */

filter.addEventListener("click", () => {
    showFavorites = !showFavorites;
    fillList();
});
search.addEventListener("input", fillList);
$("favorite").addEventListener("click", () => {
    selected.favorite = !selected.favorite;
    select(selected);
    fillList();
});

fillList();
select(selected);
