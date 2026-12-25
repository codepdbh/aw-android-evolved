package com.mw2.recomp

import android.content.Context
import java.io.File

/**
 * A folder of the player's own with the game already out of its discs: the
 * game disc's files, and the install disc's two packages (Advanced Warfare),
 * together or in folders of their own. The game is played from where it
 * lies: nothing is copied, so a phone needs no room for it twice.
 *
 * The runtime looks for the packages beside the game folder; where they are
 * somewhere else it is told by MW2_DLC_DIR (GameActivity).
 */
object GameFolder {
    /** The install disc's packages, by the names they have on the disc. */
    val PACKAGES = listOf("41560914051BF3C0", "4156091407406280")

    class Found(val game: File, val packages: File?)

    /** How deep under the chosen folder the game may be, and how many folders are looked at in all. */
    private const val DEPTH = 4
    private const val FOLDERS = 600

    fun hasPackages(folder: File): Boolean = PACKAGES.all { File(folder, it).isFile }

    /** The game in or under [chosen], nearest first, or null when there is none for every title this app carries. */
    fun find(chosen: File): Found? {
        var game: File? = null
        var packages: File? = null
        var level = listOf(chosen)
        var seen = 0
        for (depth in 0..DEPTH) {
            val next = ArrayList<File>()
            for (folder in level) {
                if (seen++ >= FOLDERS) break
                if (game == null && Title.carried.all { File(folder, it.executable).isFile }) game = folder
                if (packages == null && hasPackages(folder)) packages = folder
                if (game != null && (packages != null || !Title.isAw)) return Found(game, packages)
                folder.listFiles { file -> file.isDirectory && !file.name.startsWith(".") }
                    ?.sortedBy { it.name.lowercase() }?.let { next.addAll(it) }
            }
            level = next
        }
        // The player may have chosen the folder with the executables itself,
        // whose packages are then in one beside it.
        val at = game ?: return null
        if (packages == null && at == chosen) packages = beside(at)
        return Found(at, packages)
    }

    private fun beside(game: File): File? {
        val dlc = File(game.absoluteFile.parentFile ?: return null, "dlc")
        return listOf(dlc, File(dlc, "00000002")).firstOrNull { hasPackages(it) }
    }

    /**
     * Sets the game up to be played from [chosen]; the sentence that says
     * what is wrong, or null when it is ready. The executables are kept for
     * the build on the phone where this app makes one, and are refused there
     * when they are not a version it has the tables for.
     */
    fun use(context: Context, chosen: File): String? {
        val found = find(chosen) ?: return context.getString(R.string.folder_not_game, chosen.path)
        if (Title.isAw && found.packages == null) return context.getString(R.string.folder_no_packages, found.game.path)
        if (GameBuild.offered(context)) {
            try {
                GameBuild.takeFromGameFolder(context, found.game.path)
            } catch (_: Exception) {
                return context.getString(R.string.folder_wrong_version, found.game.path)
            }
        }
        val prefs = Prefs(context)
        prefs.discImage = ""
        prefs.installDiscImage = ""
        prefs.packageFolder = found.packages?.path.orEmpty()
        prefs.gameDirectory = found.game.path
        return null
    }
}
