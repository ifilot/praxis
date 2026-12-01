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

#include "calculation_panel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QVBoxLayout>
#include <limits>

#include "icons.h"
#include "line_plot_widget.h"

namespace {

void set_row_visible(QFormLayout* form, QWidget* field, bool visible) {
    field->setVisible(visible);
    if(QWidget* label = form->labelForField(field)) {
        label->setVisible(visible);
    }
}

void set_item_enabled(QComboBox* combo, int index, bool enabled) {
    auto* model = qobject_cast<QStandardItemModel*>(combo->model());
    if(model != nullptr) {
        auto* item = model->item(index);
        if(item != nullptr) {
            item->setEnabled(enabled);
        }
    }
}

} // namespace

CalculationPanel::CalculationPanel(QWidget* parent) :
    QWidget(parent) {

    auto* layout = new QVBoxLayout(this);

    // ------------------------------------------------------------------
    // molecule
    // ------------------------------------------------------------------
    auto* group_mol = new QGroupBox("Molecule");
    auto* lmol = new QVBoxLayout(group_mol);
    this->label_molecule = new QLabel;
    this->label_molecule->setWordWrap(true);
    this->label_molecule->setTextFormat(Qt::RichText);
    lmol->addWidget(this->label_molecule);
    auto* lmolbuttons = new QHBoxLayout;
    this->button_library = new QPushButton(bluecurve_icon("accessories-dictionary"), "Library...");
    this->button_library->setToolTip("Choose one of the molecules shipped with the program");
    this->button_open = new QPushButton(bluecurve_icon("document-open"), "Open .xyz...");
    this->button_open->setToolTip("Load a molecule from an .xyz file (coordinates in angstrom)");
    lmolbuttons->addWidget(this->button_library);
    lmolbuttons->addWidget(this->button_open);
    lmol->addLayout(lmolbuttons);
    layout->addWidget(group_mol);

    // ------------------------------------------------------------------
    // calculation settings
    // ------------------------------------------------------------------
    auto* group_calc = new QGroupBox("Calculation");
    auto* form = new QFormLayout(group_calc);
    this->form_calc = form;

    this->combo_theory = new QComboBox;
    this->combo_theory->addItem("Hartree-Fock (PyQInt)", (int)Theory::HartreeFock);
    this->combo_theory->addItem("Density functional theory (PyDFT)", (int)Theory::DFT);
    this->combo_theory->setToolTip("Hartree-Fock: electron exchange is treated exactly, correlation is neglected.\n"
                                   "DFT: Kohn-Sham density functional theory, in which exchange and correlation\n"
                                   "are approximated by a functional of the electron density (closed-shell\n"
                                   "molecules with elements H-Ar, single points only).");
    form->addRow("Theory:", this->combo_theory);

    this->combo_type = new QComboBox;
    this->combo_type->addItem("Single point", (int)JobType::SinglePoint);
    this->combo_type->addItem("Geometry optimization", (int)JobType::GeometryOptimization);
    this->combo_type->addItem("Vibrational analysis", (int)JobType::VibrationalAnalysis);
    this->combo_type->setToolTip("Single point: solve the SCF equations for the given geometry.\n"
                                 "Geometry optimization: find the geometry with the lowest energy\n"
                                 "(restricted Hartree-Fock only).\n"
                                 "Vibrational analysis: harmonic frequencies and normal modes at the given geometry.");
    form->addRow("Type:", this->combo_type);

    this->combo_method = new QComboBox;
    this->combo_method->addItem("Restricted HF (RHF)", (int)HFMethod::Restricted);
    this->combo_method->addItem("Unrestricted HF (UHF)", (int)HFMethod::Unrestricted);
    this->combo_method->setToolTip("RHF: all electrons are paired (closed-shell molecules).\n"
                                   "UHF: separate orbitals for spin-up and spin-down electrons (open-shell).");
    form->addRow("Method:", this->combo_method);

    this->combo_functional = new QComboBox;
    for(const QString& f : JobSpec::available_functionals()) {
        const QString kind = f == "pbe" ? "GGA" : "LDA";
        this->combo_functional->addItem(QString("%1 (%2)").arg(JobSpec::functional_label(f), kind), f);
    }
    this->combo_functional->setToolTip("SVWN5 (LDA): Slater exchange with VWN5 correlation; depends only on the density.\n"
                                       "PBE (GGA): also depends on the gradient of the density.");
    form->addRow("Functional:", this->combo_functional);

    this->combo_basis = new QComboBox;
    for(const QString& b : JobSpec::available_basis_sets()) {
        this->combo_basis->addItem(JobSpec::basis_set_label(b), b);
    }
    this->combo_basis->setToolTip("Larger basis sets are more accurate but take (much) longer.");
    form->addRow("Basis set:", this->combo_basis);

    this->spin_charge = new QSpinBox;
    this->spin_charge->setRange(-10, 10);
    form->addRow("Charge:", this->spin_charge);

    this->spin_multiplicity = new QSpinBox;
    this->spin_multiplicity->setRange(1, 11);
    this->spin_multiplicity->setToolTip("Spin multiplicity 2S+1: 1 = singlet, 2 = doublet, 3 = triplet, ...");
    form->addRow("Multiplicity:", this->spin_multiplicity);

    this->combo_localization = new QComboBox;
    this->combo_localization->addItem("None", (int)LocalizationMethod::None);
    for(auto method : {LocalizationMethod::FosterBoys, LocalizationMethod::PipekMezey}) {
        this->combo_localization->addItem(localization_label(method), (int)method);
    }
    this->combo_localization->setToolTip("Localize the occupied canonical orbitals. UHF spin channels are localized separately.");
    form->addRow("Localization:", this->combo_localization);
    layout->addWidget(group_calc);

    // ------------------------------------------------------------------
    // advanced settings
    // ------------------------------------------------------------------
    this->button_advanced = new QPushButton("Advanced settings ▸");
    this->button_advanced->setCheckable(true);
    this->button_advanced->setFlat(true);
    this->button_advanced->setStyleSheet("text-align: left;");
    layout->addWidget(this->button_advanced);

    this->group_advanced = new QGroupBox;
    auto* adv = new QFormLayout(this->group_advanced);
    this->form_advanced = adv;
    this->spin_itermax = new QSpinBox;
    this->spin_itermax->setRange(5, 1000);
    this->spin_itermax->setValue(100);
    adv->addRow("Max. SCF iterations:", this->spin_itermax);

    this->combo_tolerance = new QComboBox;
    for(double t : {1e-6, 1e-7, 1e-8, 1e-9, 1e-10, 1e-12}) {
        this->combo_tolerance->addItem(QString::number(t, 'g', 1), t);
    }
    this->combo_tolerance->setCurrentIndex(3);
    this->combo_tolerance->setToolTip("SCF stops when the energy changes less than this (Ht) between iterations");
    adv->addRow("Energy tolerance (Ht):", this->combo_tolerance);

    this->check_diis = new QCheckBox("Use DIIS acceleration");
    this->check_diis->setChecked(true);
    adv->addRow(this->check_diis);

    this->combo_ortho = new QComboBox;
    this->combo_ortho->addItem("Canonical", "canonical");
    this->combo_ortho->addItem("Symmetric", "symmetric");
    adv->addRow("Orthogonalization:", this->combo_ortho);

    this->combo_gtol = new QComboBox;
    for(double t : {1e-3, 1e-4, 1e-5, 1e-6}) {
        this->combo_gtol->addItem(QString::number(t, 'g', 1), t);
    }
    this->combo_gtol->setCurrentIndex(2);
    this->combo_gtol->setToolTip("Geometry optimization stops when the gradient is smaller than this (Ht/bohr)");
    adv->addRow("Gradient tolerance:", this->combo_gtol);

    this->combo_grid = new QComboBox;
    this->combo_grid->addItem("Default (H: 50, others: 110)", 0);
    for(int n : JobSpec::available_angular_points()) {
        this->combo_grid->addItem(QString("%1 per atom").arg(n), n);
    }
    this->combo_grid->setToolTip("Number of Lebedev points on each radial shell of the atomic integration grids.\n"
                                 "More points integrate the exchange-correlation energy more accurately,\n"
                                 "but take longer.");
    adv->addRow("Angular grid points:", this->combo_grid);

    this->combo_eri_engine = new QComboBox;
    this->combo_eri_engine->addItem("Cached Hellsing", "hellsing");
    this->combo_eri_engine->addItem("Direct Hellsing", "hellsing_direct");
    this->combo_eri_engine->addItem("Block Huzinaga", "huzinaga");
    this->combo_eri_engine->addItem("Scalar Huzinaga", "huzinaga_scalar");
    this->combo_eri_engine->addItem("Rys quadrature", "rys");
    this->combo_eri_engine->addItem("Automatic", "auto");
    adv->addRow("ERI engine:", this->combo_eri_engine);

    this->combo_eri_storage = new QComboBox;
    this->combo_eri_storage->addItem("Dense", "dense");
    this->combo_eri_storage->addItem("Packed", "packed");
    this->combo_eri_storage->setToolTip("Packed storage keeps only symmetry-unique electron-repulsion integrals.");
    adv->addRow("ERI storage:", this->combo_eri_storage);
    this->check_eri_profile = new QCheckBox("Profile a separate ERI build");
    this->check_eri_profile->setToolTip("Build the integrals a second time to measure timings and automatic engine routes.");
    adv->addRow(this->check_eri_profile);

    this->combo_guess = new QComboBox;
    this->combo_guess->addItem("Superposition of atomic densities", "sad");
    this->combo_guess->addItem("Core Hamiltonian", "core");
    adv->addRow("Initial SCF guess:", this->combo_guess);
    this->check_stability = new QCheckBox("Check internal RHF stability");
    this->check_stability->setChecked(true);
    adv->addRow(this->check_stability);

    this->check_gradient = new QCheckBox("Calculate nuclear energy gradient");
    adv->addRow(this->check_gradient);
    this->check_dipole = new QCheckBox("Calculate dipole and position integrals");
    adv->addRow(this->check_dipole);
    this->dipole_origin = new QWidget;
    auto* origin_layout = new QHBoxLayout(this->dipole_origin);
    origin_layout->setContentsMargins(0, 0, 0, 0);
    for(size_t i = 0; i < this->origin_coords.size(); ++i) {
        auto* coord = new QDoubleSpinBox;
        coord->setDecimals(6);
        coord->setRange(-1e6, 1e6);
        coord->setPrefix(QString("xyz").mid(i, 1) + " ");
        this->origin_coords[i] = coord;
        origin_layout->addWidget(coord);
    }
    adv->addRow("Dipole origin (bohr):", this->dipole_origin);

    this->vibration_step = new QDoubleSpinBox;
    this->vibration_step->setDecimals(6);
    this->vibration_step->setRange(1e-6, 1.0);
    this->vibration_step->setSingleStep(0.0001);
    this->vibration_step->setValue(0.001);
    adv->addRow("Displacement (bohr):", this->vibration_step);
    this->isotope_masses = new QLineEdit;
    this->isotope_masses->setPlaceholderText("Element defaults");
    this->isotope_masses->setToolTip("Optional masses in molecule order, separated by spaces or commas.");
    adv->addRow("Isotope masses (u):", this->isotope_masses);

    this->salc_controls = new QWidget;
    auto* salc_layout = new QHBoxLayout(this->salc_controls);
    salc_layout->setContentsMargins(0, 0, 0, 0);
    auto* load_salcs = new QPushButton("Load JSON…");
    auto* clear_salcs = new QPushButton("Clear");
    this->label_salcs = new QLabel;
    salc_layout->addWidget(load_salcs);
    salc_layout->addWidget(clear_salcs);
    salc_layout->addWidget(this->label_salcs, 1);
    this->salc_controls->setToolTip("Load a coefficients matrix with one row per SALC and one column per atomic basis function.");
    adv->addRow("Symmetry-adapted basis:", this->salc_controls);
    connect(load_salcs, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this, "Open SALC coefficients", {}, "JSON files (*.json)");
        if(path.isEmpty()) {
            return;
        }
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, "Cannot read SALC coefficients", file.errorString());
            return;
        }
        const QJsonObject input = QJsonDocument::fromJson(file.readAll()).object();
        if(!input["coefficients"].isArray()) {
            QMessageBox::warning(this, "Invalid SALC file", "Provide a JSON object with a coefficients matrix.");
            return;
        }
        this->salcs = input;
        this->update_state();
    });
    connect(clear_salcs, &QPushButton::clicked, this, [this]() {
        this->salcs = {};
        this->update_state();
    });

    this->combo_pm_population = new QComboBox;
    this->combo_pm_population->addItem("Mulliken", "mulliken");
    this->combo_pm_population->addItem("Löwdin", "lowdin");
    adv->addRow("Pipek-Mezey populations:", this->combo_pm_population);
    this->check_pm_frozen_core = new QCheckBox("Freeze core orbitals");
    adv->addRow(this->check_pm_frozen_core);
    this->spin_localization_runners = new QSpinBox;
    this->spin_localization_runners->setRange(1, 1000);
    adv->addRow("Localization runners:", this->spin_localization_runners);
    this->spin_localization_seed = new QSpinBox;
    this->spin_localization_seed->setRange(0, std::numeric_limits<int>::max());
    this->spin_localization_seed->setValue(42);
    adv->addRow("Localization seed:", this->spin_localization_seed);

    this->label_pyqint_note = new QLabel("Additional Hartree-Fock settings are available with PyQInt 1.6.");
    this->label_pyqint_note->setWordWrap(true);
    adv->addRow(this->label_pyqint_note);

    this->label_dft_note = new QLabel("PyDFT always uses DIIS acceleration, canonical orthogonalization "
                                      "and at most 100 SCF iterations.");
    this->label_dft_note->setWordWrap(true);
    this->label_dft_note->setStyleSheet("color: gray;");
    adv->addRow(this->label_dft_note);
    this->group_advanced->setVisible(false);
    layout->addWidget(this->group_advanced);

    // ------------------------------------------------------------------
    // run
    // ------------------------------------------------------------------
    this->label_validation = new QLabel;
    this->label_validation->setWordWrap(true);
    this->label_validation->setStyleSheet("color: #c62828;");
    layout->addWidget(this->label_validation);

    auto* lrun = new QHBoxLayout;
    this->button_run = new QPushButton(bluecurve_icon("media-playback-start"), "Run calculation");
    this->button_run->setDefault(true);
    QFont bold = this->button_run->font();
    bold.setBold(true);
    this->button_run->setFont(bold);
    this->button_run->setMinimumHeight(32);
    this->button_cancel = new QPushButton(bluecurve_icon("stop"), "Cancel");
    this->button_cancel->setMinimumHeight(32);
    lrun->addWidget(this->button_run, 1);
    lrun->addWidget(this->button_cancel);
    layout->addLayout(lrun);

    this->label_status = new QLabel;
    this->label_status->setWordWrap(true);
    layout->addWidget(this->label_status);

    this->plot_scf = new LinePlotWidget;
    this->plot_scf->set_labels("SCF convergence", "Iteration", "Energy (Ht)");
    this->plot_scf->setMinimumHeight(160);
    layout->addWidget(this->plot_scf, 1);

    // ------------------------------------------------------------------
    // connections
    // ------------------------------------------------------------------
    connect(this->button_library, &QPushButton::clicked, this, &CalculationPanel::library_requested);
    connect(this->button_open, &QPushButton::clicked, this, &CalculationPanel::open_requested);
    connect(this->button_run, &QPushButton::clicked, this, [this]() {
        emit run_requested(this->get_spec());
    });
    connect(this->button_cancel, &QPushButton::clicked, this, &CalculationPanel::cancel_requested);
    connect(this->button_advanced, &QPushButton::toggled, this, [this](bool on) {
        this->group_advanced->setVisible(on);
        this->button_advanced->setText(on ? "Advanced settings ▾" : "Advanced settings ▸");
    });

    connect(this->spin_charge, &QSpinBox::valueChanged, this, [this]() {
        this->fix_spin_state();
        this->update_molecule_label();
        this->update_state();
    });
    connect(this->spin_multiplicity, &QSpinBox::valueChanged, this, [this](int mult) {
        // open-shell systems require UHF
        if(mult > 1 && !this->is_dft() && this->combo_method->currentData().toInt() == (int)HFMethod::Restricted) {
            this->combo_method->setCurrentIndex(this->combo_method->findData((int)HFMethod::Unrestricted));
        }
        this->update_state();
    });
    for(auto* combo : {this->combo_theory, this->combo_type, this->combo_method, this->combo_functional,
                       this->combo_basis, this->combo_grid, this->combo_localization, this->combo_eri_engine,
                       this->combo_eri_storage, this->combo_guess}) {
        connect(combo, &QComboBox::currentIndexChanged, this, &CalculationPanel::update_state);
    }
    for(auto* box : {this->check_eri_profile, this->check_stability, this->check_gradient, this->check_dipole}) {
        connect(box, &QCheckBox::toggled, this, &CalculationPanel::update_state);
    }
    connect(this->isotope_masses, &QLineEdit::textChanged, this, &CalculationPanel::update_state);

    this->update_molecule_label();
    this->update_state();
}

JobSpec CalculationPanel::get_spec() const {
    JobSpec spec;
    spec.molecule = this->molecule;
    spec.type = (JobType)this->combo_type->currentData().toInt();
    spec.theory = (Theory)this->combo_theory->currentData().toInt();
    spec.method = (HFMethod)this->combo_method->currentData().toInt();
    spec.functional = this->combo_functional->currentData().toString();
    spec.angular_points = this->combo_grid->currentData().toInt();
    spec.basis = this->combo_basis->currentData().toString();
    spec.charge = this->spin_charge->value();
    spec.multiplicity = this->spin_multiplicity->value();
    spec.localization.method = (LocalizationMethod)this->combo_localization->currentData().toInt();
    spec.localization.population = this->combo_pm_population->currentData().toString();
    spec.localization.frozen_core = this->check_pm_frozen_core->isChecked();
    spec.localization.runners = this->spin_localization_runners->value();
    spec.localization.seed = this->spin_localization_seed->value();
    spec.itermax = this->spin_itermax->value();
    spec.tolerance = this->combo_tolerance->currentData().toDouble();
    spec.use_diis = this->check_diis->isChecked();
    spec.ortho = this->combo_ortho->currentData().toString();
    spec.gtol = this->combo_gtol->currentData().toDouble();
    if(!spec.is_dft() && spec.type != JobType::GeometryOptimization) {
        spec.eri_engine = this->combo_eri_engine->currentData().toString();
        spec.eri_storage = this->combo_eri_storage->currentData().toString();
        spec.profile_eri = this->check_eri_profile->isChecked();
        spec.guess = this->combo_guess->currentData().toString();
        spec.stability = spec.method != HFMethod::Restricted || this->check_stability->isChecked();
        spec.gradient = this->check_gradient->isChecked();
        spec.dipole = this->check_dipole->isChecked();
        spec.dipole_origin = {this->origin_coords[0]->value(), this->origin_coords[1]->value(),
                              this->origin_coords[2]->value()};
        spec.salcs = this->salcs;
    }
    if(spec.type == JobType::VibrationalAnalysis) {
        spec.vibration_step = this->vibration_step->value();
        const auto tokens = this->isotope_masses->text().split(QRegularExpression("[,\\s]+"), Qt::SkipEmptyParts);
        for(const QString& token : tokens) {
            bool ok = false;
            const double mass = token.toDouble(&ok);
            spec.isotope_masses.push_back(ok ? mass : std::numeric_limits<double>::quiet_NaN());
        }
    }
    return spec;
}

void CalculationPanel::set_molecule(const Molecule& mol) {
    this->molecule = mol;
    this->salcs = {};
    this->isotope_masses->clear();
    {
        QSignalBlocker blocker(this->spin_charge);
        this->spin_charge->setValue(0);
    }
    this->fix_spin_state();
    this->update_molecule_label();
    this->update_state();
    this->plot_scf->clear();
    this->label_status->clear();
}

void CalculationPanel::load_settings(const JobResult& result) {
    const QJsonObject& job = result.job;
    auto select = [](QComboBox* combo, const QVariant& data) {
        const int idx = combo->findData(data);
        if(idx >= 0) {
            combo->setCurrentIndex(idx);
        }
    };

    // the result itself is authoritative; the echoed job settings fill in the rest
    select(this->combo_theory, (int)(result.is_dft() ? Theory::DFT : Theory::HartreeFock));
    if(result.is_dft()) {
        select(this->combo_functional, result.functional);
        select(this->combo_grid, job["angular_points"].toInt(0));
    } else {
        select(this->combo_method, (int)(result.is_unrestricted() ? HFMethod::Unrestricted : HFMethod::Restricted));
    }
    select(this->combo_type, (int)(result.optimization ? JobType::GeometryOptimization :
                                   result.vibrations ? JobType::VibrationalAnalysis : JobType::SinglePoint));
    if(job.contains("basis")) {
        select(this->combo_basis, job["basis"].toString());
    }
    {
        QSignalBlocker blocker(this->spin_charge);
        this->spin_charge->setValue(result.charge);
    }
    this->spin_multiplicity->setValue(result.multiplicity);
    const QString localizer = job["localization"].toString();
    const auto localization = localizer == "Pipek-Mezey" ? LocalizationMethod::PipekMezey :
                              localizer == "Foster-Boys" || job["foster_boys"].toBool() ?
                              LocalizationMethod::FosterBoys : LocalizationMethod::None;
    select(this->combo_localization, (int)localization);
    const QJsonObject loc_settings = job["localization_settings"].toObject();
    select(this->combo_pm_population, loc_settings["population"].toString("mulliken"));
    this->check_pm_frozen_core->setChecked(loc_settings["frozen_core"].toBool());
    this->spin_localization_runners->setValue(loc_settings["runners"].toInt(1));
    this->spin_localization_seed->setValue(loc_settings["seed"].toInt(42));
    if(job.contains("itermax")) {
        this->spin_itermax->setValue(job["itermax"].toInt());
    }
    if(job.contains("use_diis")) {
        this->check_diis->setChecked(job["use_diis"].toBool());
    }
    select(this->combo_ortho, job["ortho"].toString("canonical"));
    select(this->combo_tolerance, job["tolerance"].toDouble(1e-9));
    select(this->combo_gtol, job["gtol"].toDouble(1e-5));
    select(this->combo_eri_engine, job["eri_engine"].toString("hellsing"));
    select(this->combo_eri_storage, job["eri_storage"].toString("dense"));
    this->check_eri_profile->setChecked(job["profile_eri"].toBool());
    select(this->combo_guess, job["guess"].toString("sad"));
    this->check_stability->setChecked(job["stability"].toBool(true));
    this->check_dipole->setChecked(job["dipole"].toBool());
    const auto origin = job["dipole_origin"].toArray();
    for(size_t i = 0; i < this->origin_coords.size(); ++i) {
        this->origin_coords[i]->setValue(i < size_t(origin.size()) ? origin.at(i).toDouble() : 0.0);
    }
    this->check_gradient->setChecked(job["gradient"].toBool());
    this->vibration_step->setValue(job["vibration_step"].toDouble(0.001));
    QStringList masses;
    for(const auto& mass : job["isotope_masses"].toArray()) {
        masses << QString::number(mass.toDouble(), 'g', 16);
    }
    this->isotope_masses->setText(masses.join(", "));
    this->salcs = job["salcs"].toObject();

    this->update_molecule_label();
    this->update_state();
}

void CalculationPanel::fix_spin_state() {
    // choose the lowest multiplicity compatible with the number of electrons
    const int ne = this->molecule.nuclear_charge() - this->spin_charge->value();
    const int mult = this->spin_multiplicity->value();
    if((ne - (mult - 1)) % 2 != 0) {
        this->spin_multiplicity->setValue(ne % 2 == 0 ? 1 : 2);
    }
}

void CalculationPanel::update_molecule_label() {
    if(this->molecule.empty()) {
        this->label_molecule->setText("<i>No molecule loaded</i>");
        return;
    }
    const int ne = this->molecule.nuclear_charge() - this->spin_charge->value();
    this->label_molecule->setText(QString("<b>%1</b><br>%2 &middot; %3 atoms &middot; %4 electrons")
        .arg(this->molecule.get_name().toHtmlEscaped(), this->molecule.formula_html())
        .arg(this->molecule.size()).arg(ne));
}

bool CalculationPanel::is_dft() const {
    return this->combo_theory->currentData().toInt() == (int)Theory::DFT;
}

void CalculationPanel::update_state() {
    const bool dft = this->is_dft();
    const bool restricted = dft || this->combo_method->currentData().toInt() == (int)HFMethod::Restricted;
    auto type = (JobType)this->combo_type->currentData().toInt();
    if((dft && type != JobType::SinglePoint) || (!restricted && type == JobType::GeometryOptimization)) {
        const QSignalBlocker blocker(this->combo_type);
        this->combo_type->setCurrentIndex(0);
        type = JobType::SinglePoint;
    }
    const bool geomopt = type == JobType::GeometryOptimization;
    const bool vibrations = type == JobType::VibrationalAnalysis;
    const bool hf_options = !dft && !geomopt;
    // Keep settings from a reopened result visible even when the current interpreter is older.
    const bool show_hf_options = hf_options && (this->pyqint_16 || this->get_spec().requires_pyqint_16());
    const auto localization = (LocalizationMethod)this->combo_localization->currentData().toInt();
    const bool pipek = localization == LocalizationMethod::PipekMezey;

    // Hartree-Fock (PyQInt) and DFT (PyDFT) have different settings
    set_row_visible(this->form_calc, this->combo_method, !dft);
    set_row_visible(this->form_calc, this->combo_functional, dft);
    set_row_visible(this->form_advanced, this->spin_itermax, hf_options);
    set_row_visible(this->form_advanced, this->combo_ortho, hf_options);
    set_row_visible(this->form_advanced, this->combo_gtol, geomopt);
    set_row_visible(this->form_advanced, this->combo_tolerance, !geomopt);
    set_row_visible(this->form_advanced, this->combo_grid, dft);
    this->check_diis->setVisible(hf_options);
    this->label_dft_note->setVisible(dft);

    set_item_enabled(this->combo_type, 1, restricted && !dft);
    set_item_enabled(this->combo_type, 2, !dft && this->pyqint_16);
    set_item_enabled(this->combo_localization, 1, restricted || this->pyqint_16);
    set_item_enabled(this->combo_localization, 2, this->pyqint_16 && (!hf_options || this->salcs.isEmpty()));
    this->label_pyqint_note->setVisible(!dft && !this->pyqint_16);
    for(QWidget* field : std::initializer_list<QWidget*>{this->combo_eri_engine, this->combo_eri_storage,
            this->check_eri_profile, this->combo_guess, this->check_gradient, this->check_dipole, this->salc_controls}) {
        set_row_visible(this->form_advanced, field, show_hf_options);
    }
    this->check_stability->setVisible(show_hf_options && restricted);
    set_row_visible(this->form_advanced, this->dipole_origin, show_hf_options && this->check_dipole->isChecked());
    set_row_visible(this->form_advanced, this->vibration_step, vibrations);
    set_row_visible(this->form_advanced, this->isotope_masses, vibrations);
    set_row_visible(this->form_advanced, this->combo_pm_population, pipek);
    this->check_pm_frozen_core->setVisible(pipek);
    set_row_visible(this->form_advanced, this->spin_localization_runners, localization != LocalizationMethod::None);
    set_row_visible(this->form_advanced, this->spin_localization_seed, localization != LocalizationMethod::None);
    this->label_salcs->setText(this->salcs.isEmpty() ? QString() :
        QString("%1 rows").arg(this->salcs["coefficients"].toArray().size()));

    QString problem = this->get_spec().validate();
    if(problem.isEmpty() && dft && this->environment_ready && !this->pydft_available) {
        problem = "PyDFT is not installed in the Python environment; install it via "
                  "Python → Manage environment → Use tested versions.";
    }
    if(problem.isEmpty() && this->environment_ready && !this->pyqint_16 && this->get_spec().requires_pyqint_16()) {
        problem = "These settings require PyQInt 1.6. Choose an interpreter in Python → Manage environment → Advanced.";
    }
    this->label_validation->setText(problem);
    this->label_validation->setVisible(!problem.isEmpty() && !this->molecule.empty());

    if(!this->environment_ready && !this->running) {
        this->button_run->setToolTip("The Python environment is not ready yet (see Python → Manage environment)");
    } else {
        this->button_run->setToolTip(QString());
    }

    this->button_run->setEnabled(!this->running && problem.isEmpty() && this->environment_ready);
    this->button_cancel->setEnabled(this->running);

    for(QWidget* w : std::initializer_list<QWidget*>{
            this->button_library, this->button_open, this->combo_theory, this->combo_type, this->combo_method,
            this->combo_functional, this->combo_basis, this->combo_localization, this->spin_charge,
            this->spin_multiplicity, this->group_advanced}) {
        w->setEnabled(!this->running);
    }
}

void CalculationPanel::set_running(bool _running) {
    this->running = _running;
    if(_running) {
        this->plot_scf->clear();
        this->plot_scf->set_labels("SCF convergence", "Iteration", "Energy (Ht)");
        this->plot_scf->set_x_offset(0);
    }
    this->update_state();
}

void CalculationPanel::set_environment_ready(bool ready, bool _pydft_available, bool _pyqint_16) {
    this->environment_ready = ready;
    this->pydft_available = _pydft_available;
    this->pyqint_16 = _pyqint_16;
    this->update_state();
}

void CalculationPanel::set_status(const QString& text) {
    this->label_status->setText(text);
}

void CalculationPanel::on_scf_iteration(int iteration, double energy) {
    // a new SCF cycle starts (e.g. during a geometry optimization)
    if(iteration == 0) {
        this->plot_scf->clear();
    }
    this->plot_scf->append(energy);
    this->label_status->setText(QString("SCF iteration %1: E = %2 Ht").arg(iteration).arg(energy, 0, 'f', 8));
}

void CalculationPanel::on_optimization_step(int step, double energy) {
    if(step == 1) {
        this->plot_scf->clear();
        this->plot_scf->set_labels("Geometry optimization", "Step", "Energy (Ht)");
        this->plot_scf->set_x_offset(1);
    }
    this->plot_scf->append(energy);
    this->label_status->setText(QString("Optimization step %1: E = %2 Ht").arg(step).arg(energy, 0, 'f', 8));
}
