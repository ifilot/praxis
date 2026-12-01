/**************************************************************************
 *   This file is part of PRAXIS.                                         *
 *                                                                        *
 *   Author: Ivo Filot <ivo@ivofilot.nl>                                  *
 *                                                                        *
 *   PRAXIS is free software:                                             *
 *   you can redistribute it and/or modify it under the terms of the      *
 *   GNU General Public License as published by the Free Software         *
 *   Foundation, either version 3 of the License, or (at your option)     *
 *   any later version.                                                   *
 *                                                                        *
 *   PRAXIS is distributed in the hope that it will be useful,            *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty          *
 *   of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.              *
 *   See the GNU General Public License for more details.                 *
 *                                                                        *
 *   You should have received a copy of the GNU General Public License    *
 *   along with this program.  If not, see http://www.gnu.org/licenses/.  *
 *                                                                        *
 **************************************************************************/

#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <glm/glm.hpp>
#include <vector>

#include "data/molecule.h"

enum class JobType {
    SinglePoint,
    GeometryOptimization,
    VibrationalAnalysis,
};

enum class HFMethod {
    Restricted,
    Unrestricted,
};

/**
 * @brief Level of theory, which also determines the Python program used
 */
enum class Theory {
    HartreeFock,    // PyQInt
    DFT,            // PyDFT (Kohn-Sham density functional theory)
};

enum class LocalizationMethod { None, FosterBoys, PipekMezey };

struct LocalizationSettings {
    LocalizationMethod method = LocalizationMethod::None;
    QString population = "mulliken";
    bool frozen_core = false;
    int seed = 42;
    int runners = 1;
};

QString localization_label(LocalizationMethod method);

/**
 * @brief Everything needed to set up a PyQInt or PyDFT calculation
 */
struct JobSpec {
    /**
     * @brief Heaviest element (atomic number) for which PyDFT has grid settings
     */
    static constexpr int PYDFT_MAX_ATOMIC_NUMBER = 18;

    Molecule molecule;

    JobType type = JobType::SinglePoint;
    Theory theory = Theory::HartreeFock;
    HFMethod method = HFMethod::Restricted;     // Hartree-Fock only
    QString functional = "svwn5";               // DFT only
    int angular_points = 0;                     // DFT only; 0 = PyDFT default
    QString basis = "sto3g";
    int charge = 0;
    int multiplicity = 1;

    // SCF settings (PyDFT only uses the tolerance)
    int itermax = 100;
    double tolerance = 1e-9;
    bool use_diis = true;
    QString ortho = "canonical";

    // geometry optimization
    double gtol = 1e-5;

    // PyQInt 1.6 options for single points and vibrational analysis
    QString eri_engine = "hellsing";
    QString eri_storage = "dense";
    bool profile_eri = false;
    QString guess = "sad";
    bool stability = true;
    bool gradient = false;
    bool dipole = false;
    glm::dvec3 dipole_origin{0.0};     // bohr
    double vibration_step = 1e-3;    // bohr
    std::vector<double> isotope_masses;
    QJsonObject salcs;
    LocalizationSettings localization;

    bool requires_pyqint_16() const;

    /**
     * @brief Number of electrons
     */
    inline int nelec() const {
        return this->molecule.nuclear_charge() - this->charge;
    }

    /**
     * @brief Check whether the settings make sense
     *
     * @return empty string when valid, otherwise a human-readable reason
     */
    QString validate() const;

    /**
     * @brief Short human-readable description, e.g. "RHF/sto3g single point"
     */
    QString description() const;

    inline bool is_dft() const {
        return this->theory == Theory::DFT;
    }

    /**
     * @brief Exchange-correlation functionals of PyDFT (names as used by PyDFT)
     */
    static QStringList available_functionals();

    /**
     * @brief Label shown in the user interface for a functional name
     */
    static QString functional_label(const QString& name);

    /**
     * @brief Lebedev grid sizes offered for DFT calculations
     */
    static QList<int> available_angular_points();

    /**
     * @brief Basis sets shipped with PyQInt (file names without .json)
     */
    static QStringList available_basis_sets();

    /**
     * @brief Label shown in the user interface for a basis set name
     */
    static QString basis_set_label(const QString& name);

private:
    QString validate_dft() const;
};
