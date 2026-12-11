/* The driver of the targets (drive.js), for the ones written in TypeScript */
export interface TodoApp {
    mount(container: HTMLElement): void;
    unmount(): void;
}

export function drive(name: string, load: () => Promise<TodoApp>): Promise<void>;
