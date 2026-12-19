/* 40 made-up people, the same at each run */
const firsts = ["Ada", "Bruno", "Chloé", "Dmitri", "Elena", "Farid", "Grace", "Hugo", "Iris", "Jonas"];
const lasts = ["Moreau", "Okafor", "Lindqvist", "Tanaka"];
const roles = ["Designer", "Engineer", "Product manager", "Researcher", "Support"];
const colors = ["#e4572e", "#29335c", "#f3a712", "#669bbc", "#8a4fff", "#2a9d8f"];

export const contacts = [];

for (let i = 0; i < 40; i++) {
    const first = firsts[i % firsts.length], last = lasts[Math.floor(i / firsts.length)];

    contacts.push({
        name: `${first} ${last}`,
        initials: first[0] + last[0],
        role: roles[i % roles.length],
        color: colors[i % colors.length],
        bio: `${first} joined the team ${2 + i % 7} years ago and works on ` +
             `${["the editor", "the mobile app", "billing", "onboarding"][i % 4]}. ` +
             "Ask them about anything; they answer within the day, and usually with a drawing.",
        activity: Array.from({ length: 7 }, (_, d) => (i * 7 + d * 13) % 10 + 1),   // 1 to 10, a day each
        favorite: i % 3 === 0
    });
}
